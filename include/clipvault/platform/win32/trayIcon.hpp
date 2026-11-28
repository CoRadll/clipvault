#pragma once

#include <windows.h>

namespace clipvault::platform::win32
{
	// 托盘图标发回窗口的消息号。
	// 窗口过程里用它区分"这是托盘的回调"，lParam 的低字是具体的鼠标动作。
	// 用 WM_APP 之后的编号，避免和系统定义的消息撞车。
	constexpr UINT kTrayMessage = WM_APP + 1;

	// 在任务栏挂一个图标。成功返回 true。
	bool addTrayIcon(HWND hwnd, HICON icon, const wchar_t* tip);

	// 把图标从托盘里摘掉。
	// 进程退出前必须调一次，否则托盘上会留一个点不开、也拖不走的残影，
	// 要等鼠标划过才消失。
	void removeTrayIcon(HWND hwnd);
}
