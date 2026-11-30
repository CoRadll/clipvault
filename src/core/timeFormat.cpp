#include "clipvault/core/timeFormat.hpp"

#include <ctime>

namespace clipvault::core
{
	namespace
	{
		// Unix 毫秒 → 本地日历时间。
		// 日期类文案（几月几日）按本机时区显示，用户看到的才对得上。
		std::tm toLocalTm(std::int64_t ms)
		{
			const std::time_t seconds = static_cast<std::time_t>(ms / 1000);
			std::tm local{};
			localtime_s(&local, &seconds);
			return local;
		}
	}

	std::string formatRelativeTime(std::int64_t timestampMs, std::int64_t nowMs)
	{
		// 未来时间（时钟被调过、或记录来自另一台机器）按「刚刚」处理，
		// 不显示「负几分钟前」这种奇怪的东西
		if (timestampMs >= nowMs)
			return "刚刚";

		const std::int64_t diffMs = nowMs - timestampMs;

		const std::int64_t minutes = diffMs / (60 * 1000);
		if (minutes < 1)
			return "刚刚";
		if (minutes < 60)
			return std::to_string(minutes) + "分钟前";

		const std::int64_t hours = diffMs / (60 * 60 * 1000);
		if (hours < 24)
			return std::to_string(hours) + "小时前";
		if (hours < 48)
			return "昨天";

		// 两天以前：显示具体日期。
		// 跨年才带年份，否则角标太长
		const std::tm when = toLocalTm(timestampMs);
		const std::tm now = toLocalTm(nowMs);

		if (when.tm_year != now.tm_year)
		{
			return std::to_string(when.tm_year + 1900) + "年"
				+ std::to_string(when.tm_mon + 1) + "月"
				+ std::to_string(when.tm_mday) + "日";
		}
		return std::to_string(when.tm_mon + 1) + "月"
			+ std::to_string(when.tm_mday) + "日";
	}
}
