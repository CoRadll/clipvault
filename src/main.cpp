#include "clipvault/platform/win32/mainWindow.hpp"
#include "clipvault/core/clipStore.hpp"

#include <cstdio>

#include <windows.h>

namespace
{
	// 单实例保证用的名字。加 Global\ 前缀是为了让不同登录会话也能互相看见，
	// 不加的话只在当前会话内生效
	constexpr wchar_t kInstanceMutexName[] = L"Global\\ClipVault.SingleInstance";

	// 如果已经有实例在跑，把它叫到前面来，然后自己退出。
	// 返回 true 表示"已经有一个了，本次不该继续"
	bool activateExistingInstance()
	{
		HWND existing = FindWindowW(
			clipvault::platform::win32::kWindowClassName, nullptr);
		if (existing == nullptr)
			return false;

		// 窗口可能是隐藏状态（以后热键唤出之后），先显示再置前
		ShowWindow(existing, SW_SHOW);
		SetForegroundWindow(existing);
		return true;
	}
}

int main()
{
	// 调试开关：true 时新开一个控制台窗口，printf 的日志能看见；
	// false 时不创建任何控制台。
	//
	// 程序链接成 GUI 子系统（CMake 里的 /SUBSYSTEM:WINDOWS + /ENTRY:mainCRTStartup），
	// 所以 false 下连闪一下黑框都不会有。要调试时把这里改成 true 重新构建即可。
	constexpr bool kShowConsole = false;

	if constexpr (kShowConsole)
	{
		if (AllocConsole())
		{
			SetConsoleOutputCP(CP_UTF8);
			// 把标准输出重新指向新控制台，否则 printf 没有去处
			FILE* consoleStream = nullptr;
			freopen_s(&consoleStream, "CONOUT$", "w", stdout);
			freopen_s(&consoleStream, "CONOUT$", "w", stderr);
		}
	}

	// 用 main 而不是 WinMain：入口函数叫什么不影响窗口逻辑，
	// 用 main 配合上面的 ENTRY 设置，调试和发布共用同一份代码。

	// ---------- 单实例检查 ----------
	// 剪贴板是全局资源，两个实例会：各弹一个窗口、各自监听同一次剪贴板变化、
	// 抢同一个数据库文件。后写的那一方拿到 SQLITE_BUSY，异常再穿出消息循环就是崩溃。
	// 所以第二个实例直接把自己结束掉，只负责把已有窗口叫出来。
	HANDLE instanceMutex = CreateMutexW(nullptr, TRUE, kInstanceMutexName);
	if (instanceMutex != nullptr && GetLastError() == ERROR_ALREADY_EXISTS)
	{
		activateExistingInstance();
		CloseHandle(instanceMutex);
		return 0;
	}

	// 拿不到互斥体（极少见）就不做限制，继续跑总比起不来强
	clipvault::core::ClipStore store("clips.db");
	clipvault::platform::win32::runMainWindow(store);

	if (instanceMutex != nullptr)
		CloseHandle(instanceMutex);
	return 0;
}
