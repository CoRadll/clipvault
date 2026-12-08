#include <catch_amalgamated.hpp>

#include "clipvault/core/toUtf8.hpp"

// toUtf8 还是空实现，这些用例先挂 [.] 隐藏标签，不进入 build.bat test。
// 实现完成后务必把每个 TEST_CASE 后面的 "[.]" 删掉，然后跑 build.bat test。
//
// 用例本身就是规格：中文（三字节）、emoji（代理对 + 四字节）、孤立代理（替换字符）
// 各覆盖一遍，全部通过说明「UTF-16 码元 → Unicode 码点 → UTF-8 字节」这条链没断。

TEST_CASE("toUtf8：空串")
{
	REQUIRE(clipvault::core::toUtf8(L"").empty());
}

TEST_CASE("toUtf8：纯 ASCII 原样")
{
	REQUIRE(clipvault::core::toUtf8(L"abc") == "abc");
}

TEST_CASE("toUtf8：中文按三字节编码")
{
	REQUIRE(clipvault::core::toUtf8(L"你好") == std::string("\xE4\xBD\xA0\xE5\xA5\xBD"));
}

TEST_CASE("toUtf8：emoji 走代理对、编码成四字节")
{
	// U+1F600，在 UTF-16 里是两个码元：0xD83D 0xDE00
	REQUIRE(clipvault::core::toUtf8(L"😀") == std::string("\xF0\x9F\x98\x80"));
}

TEST_CASE("toUtf8：混合内容")
{
	REQUIRE(clipvault::core::toUtf8(L"a中😀") == std::string("a\xE4\xB8\xAD\xF0\x9F\x98\x80"));
}

TEST_CASE("toUtf8：孤立高代理替换为 U+FFFD")
{
	const std::wstring input(1, static_cast<wchar_t>(0xD800));
	REQUIRE(clipvault::core::toUtf8(input) == std::string("\xEF\xBF\xBD"));
}

TEST_CASE("toUtf8：孤立低代理替换为 U+FFFD")
{
	const std::wstring input(1, static_cast<wchar_t>(0xDC00));
	REQUIRE(clipvault::core::toUtf8(input) == std::string("\xEF\xBF\xBD"));
}

TEST_CASE("toUtf8：高代理后跟普通字符，只替换一个码元")
{
	// 高代理后面不是低代理时，只丢掉高代理本身，后面的字符照常编码。
	// 如果实现里错误地多吞了一个码元，这里会丢成空的。
	const std::wstring input = std::wstring(1, static_cast<wchar_t>(0xD800)) + L"a";
	REQUIRE(clipvault::core::toUtf8(input) == std::string("\xEF\xBF\xBD") + "a");
}
