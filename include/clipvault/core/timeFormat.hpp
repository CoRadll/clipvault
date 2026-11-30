#pragma once

#include <cstdint>
#include <string>

namespace clipvault::core
{
	// 把 Unix 毫秒时间戳格式化成列表角标上的相对时间，返回 UTF-8 文本。
	//
	// 分档规则：
	//   未来时间 / < 1 分钟   → 刚刚
	//   < 1 小时              → N分钟前
	//   < 24 小时             → N小时前
	//   < 48 小时             → 昨天
	//   更早                  → M月D日（跨年时是 YYYY年M月D日）
	//
	// nowMs 由调用方传入而不是函数内部取系统时间，这样单元测试可以注入
	// 固定的「现在」，结果可复现。日期部分按本机时区显示。
	std::string formatRelativeTime(std::int64_t timestampMs, std::int64_t nowMs);
}
