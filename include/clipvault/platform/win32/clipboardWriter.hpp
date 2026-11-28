#pragma once

#include <string>

namespace clipvault::platform::win32
{
	// 把 UTF-8 文本写进剪贴板，成功返回 true。
	//
	// 注意一个连锁反应：写剪贴板会触发本进程自己的 WM_CLIPBOARDUPDATE 监听，
	// 于是这条内容会走一遍「读取 → 归一化 → 入库」，把 last_used_at 刷新成当前时间，
	// 然后排到列表最上面。这是预期行为，调用方不用再手动更新时间戳。
	bool writeClipboardText(const std::string& utf8);
}
