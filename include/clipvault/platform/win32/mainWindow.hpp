#pragma once

namespace clipvault::core
{
	class ClipStore;
}
namespace clipvault::platform::win32
{
	// 窗口类名。注册窗口和创建窗口都用它；
	// 单实例检查时也要靠它找回已经在运行的那个窗口，所以放在头文件里导出
	inline constexpr wchar_t kWindowClassName[] = L"ClipVaultMainWindow";

	// 创建主窗口并进入消息循环。
	// 该函数会阻塞，直到窗口关闭；调用方收到返回即可退出进程。
	void runMainWindow(clipvault::core::ClipStore& store);
}
