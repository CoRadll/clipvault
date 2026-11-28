#include "clipvault/platform/win32/trayIcon.hpp"

#include <cstring>

#include <windows.h>
#include <shellapi.h>   // Shell_NotifyIconW

namespace clipvault::platform::win32
{
	namespace
	{
		// 一个窗口可以挂多个托盘图标，uID 用来区分。
		// 本项目只挂一个，固定写 1，加和删必须用同一个值。
		constexpr UINT kIconId = 1;

		void fillCommon(NOTIFYICONDATAW& data, HWND hwnd)
		{
			data.cbSize = sizeof(data);
			data.hWnd = hwnd;
			data.uID = kIconId;
		}
	}

	bool addTrayIcon(HWND hwnd, HICON icon, const wchar_t* tip)
	{
		NOTIFYICONDATAW data{};
		fillCommon(data, hwnd);

		// 三个标志分别表示：要显示图标、要收鼠标消息、要显示悬停提示
		data.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
		data.uCallbackMessage = kTrayMessage;
		data.hIcon = icon;

		// szTip 是定长数组，用带长度限制的拷贝，超长部分自动截断
		wcsncpy_s(data.szTip, sizeof(data.szTip) / sizeof(data.szTip[0]), tip, _TRUNCATE);

		if (!Shell_NotifyIconW(NIM_ADD, &data))
			return false;

		// 声明使用第 4 版协议。不声明的话在部分系统上会出现
		// "加进去了但渲染不出来"。声明之后右键走 WM_CONTEXTMENU 而不是
		// WM_RBUTTONUP，两种消息在窗口过程里都处理了
		data.uVersion = NOTIFYICON_VERSION_4;
		Shell_NotifyIconW(NIM_SETVERSION, &data);

		return true;
	}

	void removeTrayIcon(HWND hwnd)
	{
		// 删除只需要窗口句柄和 uID 两个字段，其余留空
		NOTIFYICONDATAW data{};
		fillCommon(data, hwnd);
		Shell_NotifyIconW(NIM_DELETE, &data);
	}
}
