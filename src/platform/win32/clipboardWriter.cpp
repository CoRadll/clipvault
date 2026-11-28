#include "clipvault/platform/win32/clipboardWriter.hpp"

#include <cstring>
#include <string>

#include <windows.h>

namespace clipvault::platform::win32
{
	namespace
	{
		// UTF-8 → UTF-16。内容是空的或不是合法 UTF-8 时返回空串。
		std::wstring toWide(const std::string& utf8)
		{
			if (utf8.empty())
				return {};

			const int needed = MultiByteToWideChar(CP_UTF8, 0, utf8.data(),
				static_cast<int>(utf8.size()), nullptr, 0);
			if (needed <= 0)
				return {};

			std::wstring wide(static_cast<std::size_t>(needed), L'\0');
			MultiByteToWideChar(CP_UTF8, 0, utf8.data(),
				static_cast<int>(utf8.size()), wide.data(), needed);
			return wide;
		}
	}

	bool writeClipboardText(const std::string& utf8)
	{
		const std::wstring wide = toWide(utf8);
		if (wide.empty())
			return false;

		// 写之前先抢剪贴板。抢不到说明被别的程序占着，
		// 和读的操作一样重试几次，超过就算了
		int attempt = 0;
		while (!OpenClipboard(nullptr))
		{
			Sleep(10);
			if (++attempt >= 5)
				return false;
		}

		// 必须清空才能设新内容：SetClipboardData 要求剪贴板是空的，
		// 而且 Clear 顺带把所有权转给当前任务
		if (!EmptyClipboard())
		{
			CloseClipboard();
			return false;
		}

		// 剪贴板要求可移动内存（GMEM_MOVEABLE），
		// 长度要把结尾那个 '\0' 一起算进去，否则对方读到的字符串没终止符
		const std::size_t byteCount = (wide.size() + 1) * sizeof(wchar_t);
		HGLOBAL handle = GlobalAlloc(GMEM_MOVEABLE, byteCount);
		if (handle == nullptr)
		{
			CloseClipboard();
			return false;
		}

		void* buffer = GlobalLock(handle);
		if (buffer == nullptr)
		{
			GlobalFree(handle);
			CloseClipboard();
			return false;
		}

		std::memcpy(buffer, wide.c_str(), byteCount);
		GlobalUnlock(handle);

		// SetClipboardData 成功后内存归系统所有，绝对不能再 GlobalFree，
		// 否则系统之后用到已释放的句柄会崩。只有失败时才是自己收拾
		if (SetClipboardData(CF_UNICODETEXT, handle) == nullptr)
		{
			GlobalFree(handle);
			CloseClipboard();
			return false;
		}

		CloseClipboard();
		return true;
	}
}
