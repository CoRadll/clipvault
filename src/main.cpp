#include "clipvault/platform/win32/mainWindow.hpp"
#include "clipvault/platform/win32/config.hpp"   // loadConfig / saveConfig / AppConfig
#include "clipvault/core/clipStore.hpp"
#include "clipvault/core/toUtf8.hpp"

#include <cstdio>
#include <exception>
#include <memory>
#include <string>

#include <windows.h>
#include <objbase.h>   // CoTaskMemFree
#include <shlobj.h>    // SHGetKnownFolderPath / FOLDERID_LocalAppData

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

	// 数据目录固定为 %LOCALAPPDATA%\ClipVault。
	// 不放在 exe 旁边：Program Files 下没有写权限（64 位进程也不参与 UAC 虚拟化），
	// 而用户会把单个 exe 拖到桌面或盘根目录，数据跟着散落。
	// 失败（极少见）返回空串，调用方会弹框提示。
	std::wstring resolveDataDirectory()
	{
		PWSTR localAppData = nullptr;
		// KF_FLAG_DEFAULT：目录已存在就直接用，不额外创建
		if (SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_DEFAULT,
			nullptr, &localAppData) != S_OK)
		{
			return {};
		}

		std::wstring directory(localAppData);
		// SHGetKnownFolderPath 的内存归 COM 分配器管，必须用 CoTaskMemFree 释放
		CoTaskMemFree(localAppData);

		directory += L"\\ClipVault";
		return directory;
	}

	// LOCALAPPDATA 本身一定存在，所以只需要建最后一层。
	// 已存在（ERROR_ALREADY_EXISTS）也算成功，不能当失败处理
	bool ensureDirectory(const std::wstring& directory)
	{
		if (CreateDirectoryW(directory.c_str(), nullptr) != 0)
			return true;

		return GetLastError() == ERROR_ALREADY_EXISTS;
	}

	// MessageBoxW 要宽字符，而数据库错误消息是 UTF-8（含 sqlite3_errmsg 的原文）。
	// 只在启动失败这一条路径上用，所以放在 main.cpp 而不是 core
	std::wstring widen(const std::string& utf8)
	{
		if (utf8.empty())
			return {};

		const int needed = MultiByteToWideChar(
			CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
		if (needed <= 0)
			return {};

		std::wstring wide(static_cast<std::size_t>(needed), L'\0');
		MultiByteToWideChar(
			CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()),
			wide.data(), needed);
		return wide;
	}

	// GUI 子系统下没有控制台，启动失败只能靠弹框让用户知道，
	// 否则现象就是「双击了，什么也没发生」
	void showStartupError(const std::wstring& message)
	{
		MessageBoxW(nullptr, message.c_str(), L"ClipVault", MB_ICONERROR | MB_OK);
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

	// ---------- 数据目录 ----------
	// 数据库放 %LOCALAPPDATA%\ClipVault\clips.db，不依赖当前工作目录。
	// 以前写相对路径 "clips.db"，双击和从资源管理器启动会落在不同的地方。
	const std::wstring dataDirectory = resolveDataDirectory();
	if (dataDirectory.empty() || !ensureDirectory(dataDirectory))
	{
		showStartupError(L"无法创建数据目录：\n" + dataDirectory +
			L"\n\n请检查磁盘空间和目录权限。");
		if (instanceMutex != nullptr)
			CloseHandle(instanceMutex);
		return 1;
	}

	const std::wstring dbPath = dataDirectory + L"\\clips.db";
	const std::wstring configPath = dataDirectory + L"\\config.ini";
	// SQLite 只接受 UTF-8 路径；Windows 的路径是 UTF-16，必须转
	const std::string dbPathUtf8 = clipvault::core::toUtf8(dbPath);

	// ---------- 打开数据库 ----------
	// 构造失败会抛异常（目录不可写、磁盘满、文件损坏等），不能让它穿过消息循环，
	// 否则在 Debug CRT 下表现为 abort()，用户只看到程序一闪而过
	std::unique_ptr<clipvault::core::ClipStore> store;
	try
	{
		store = std::make_unique<clipvault::core::ClipStore>(dbPathUtf8);
	}
	catch (const std::exception& error)
	{
		showStartupError(L"无法打开数据库：\n" + dbPath + L"\n\n" + widen(error.what()));
		if (instanceMutex != nullptr)
			CloseHandle(instanceMutex);
		return 1;
	}

	// 配置文件不存在就先生成一份默认的，用户随时能看到并手改
	if (GetFileAttributesW(configPath.c_str()) == INVALID_FILE_ATTRIBUTES)
	{
		if (!clipvault::platform::win32::saveConfig(
			configPath, clipvault::platform::win32::AppConfig{}))
		{
			std::printf("[config] create default failed\n");
		}
	}

	clipvault::platform::win32::runMainWindow(*store, configPath);

	if (instanceMutex != nullptr)
		CloseHandle(instanceMutex);
	return 0;
}
