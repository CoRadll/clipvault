#include <catch_amalgamated.hpp>

#include "clipvault/core/timeFormat.hpp"

using clipvault::core::formatRelativeTime;

namespace
{
	constexpr std::int64_t kSecond = 1000;
	constexpr std::int64_t kMinute = 60 * kSecond;
	constexpr std::int64_t kHour = 60 * kMinute;

	// 固定的「现在」。数值本身不重要，只用来构造相对差 ——
	// 用假时钟才能让分档结果稳定可复现，不随机器真实时间抖动
	constexpr std::int64_t kNow = 1764576000000LL;   // 2025-12-01 08:00:00 UTC

	// 6 天前的日期用 72 小时表示，用于测试「显示月日」这一档
	constexpr std::int64_t kThreeDays = 72 * kHour;

	// 2026-01-05 08:00 UTC，比 kNow 晚 35 天，用来造跨年场景
	constexpr std::int64_t kNextYearNow = kNow + 35LL * 24 * kHour;
}

TEST_CASE("时间：未来时间按刚刚处理", "[timeFormat]")
{
	REQUIRE(formatRelativeTime(kNow + 5 * kSecond, kNow) == "刚刚");
}

TEST_CASE("时间：不足一分钟是刚刚", "[timeFormat]")
{
	REQUIRE(formatRelativeTime(kNow - 1 * kSecond, kNow) == "刚刚");
	REQUIRE(formatRelativeTime(kNow - 59 * kSecond, kNow) == "刚刚");
}

TEST_CASE("时间：刚好一分钟", "[timeFormat]")
{
	REQUIRE(formatRelativeTime(kNow - 1 * kMinute, kNow) == "1分钟前");
}

TEST_CASE("时间：分钟档", "[timeFormat]")
{
	REQUIRE(formatRelativeTime(kNow - 3 * kMinute, kNow) == "3分钟前");
	REQUIRE(formatRelativeTime(kNow - 59 * kMinute, kNow) == "59分钟前");
}

TEST_CASE("时间：刚好一小时", "[timeFormat]")
{
	REQUIRE(formatRelativeTime(kNow - 1 * kHour, kNow) == "1小时前");
}

TEST_CASE("时间：小时档", "[timeFormat]")
{
	REQUIRE(formatRelativeTime(kNow - 5 * kHour, kNow) == "5小时前");
	REQUIRE(formatRelativeTime(kNow - 23 * kHour, kNow) == "23小时前");
}

TEST_CASE("时间：一天到两天之间显示昨天", "[timeFormat]")
{
	REQUIRE(formatRelativeTime(kNow - 24 * kHour, kNow) == "昨天");
	REQUIRE(formatRelativeTime(kNow - 47 * kHour, kNow) == "昨天");
}

TEST_CASE("时间：更早显示月日", "[timeFormat]")
{
	const std::string text = formatRelativeTime(kNow - kThreeDays, kNow);
	REQUIRE(text.find("月") != std::string::npos);
	REQUIRE(text.find("日") != std::string::npos);
	// 同一年不带年份
	REQUIRE(text.find("年") == std::string::npos);
}

TEST_CASE("时间：跨年显示年份", "[timeFormat]")
{
	// 2026-01-05 往前 6 天是 2025-12-30，任何时区都跨年
	const std::string text = formatRelativeTime(kNextYearNow - 6LL * 24 * kHour, kNextYearNow);
	REQUIRE(text.find("2025年") != std::string::npos);
}
