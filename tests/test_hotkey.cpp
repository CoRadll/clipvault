#include <catch_amalgamated.hpp>

#include "clipvault/core/hotkey.hpp"

using clipvault::core::formatKey;
using clipvault::core::formatModifiers;
using clipvault::core::Hotkey;
using clipvault::core::kDefaultKey;
using clipvault::core::kDefaultMods;
using clipvault::core::kModAlt;
using clipvault::core::kModControl;
using clipvault::core::kModShift;
using clipvault::core::kModWin;
using clipvault::core::parseHotkey;

TEST_CASE("热键：默认组合")
{
	const Hotkey hk = parseHotkey(L"Ctrl+Alt", L"V");
	REQUIRE(hk.mods == (kModControl | kModAlt));
	REQUIRE(hk.key == static_cast<unsigned int>(L'V'));
}

TEST_CASE("热键：大小写和空格不敏感")
{
	const Hotkey hk = parseHotkey(L" ctrl + ALT ", L"v");
	REQUIRE(hk.mods == (kModControl | kModAlt));
	REQUIRE(hk.key == static_cast<unsigned int>(L'V'));
}

TEST_CASE("热键：单个修饰键 + F5")
{
	const Hotkey hk = parseHotkey(L"Shift", L"F5");
	REQUIRE(hk.mods == kModShift);
	REQUIRE(hk.key == 0x74u);   // VK_F5
}

TEST_CASE("热键：F12 是 F 键区间最后一个")
{
	const Hotkey hk = parseHotkey(L"Alt", L"F12");
	REQUIRE(hk.key == 0x7Bu);   // VK_F12
}

TEST_CASE("热键：数字键")
{
	const Hotkey hk = parseHotkey(L"Ctrl", L"3");
	REQUIRE(hk.key == static_cast<unsigned int>(L'3'));
}

TEST_CASE("热键：修饰键全都不认识时回退默认")
{
	const Hotkey hk = parseHotkey(L"乱写", L"V");
	REQUIRE(hk.mods == kDefaultMods);
}

TEST_CASE("热键：主键非法时回退默认键，但保留已识别的修饰键")
{
	const Hotkey hk = parseHotkey(L"Ctrl", L"??");
	REQUIRE(hk.mods == kModControl);
	REQUIRE(hk.key == kDefaultKey);
}

TEST_CASE("热键：全部乱写时整体回退默认")
{
	const Hotkey hk = parseHotkey(L"???", L"???");
	REQUIRE(hk.mods == kDefaultMods);
	REQUIRE(hk.key == kDefaultKey);
}

TEST_CASE("热键格式化：修饰键顺序固定")
{
	REQUIRE(formatModifiers(kModWin | kModAlt | kModShift | kModControl) == L"Ctrl+Shift+Alt+Win");
	REQUIRE(formatModifiers(kModControl | kModAlt) == L"Ctrl+Alt");
	REQUIRE(formatModifiers(0).empty());
}

TEST_CASE("热键格式化：按键")
{
	REQUIRE(formatKey(static_cast<unsigned int>(L'V')) == L"V");
	REQUIRE(formatKey(static_cast<unsigned int>(L'3')) == L"3");
	REQUIRE(formatKey(0x70u) == L"F1");
	REQUIRE(formatKey(0x7Bu) == L"F12");
}

TEST_CASE("热键：格式化后再解析能还原")
{
	const Hotkey origin = parseHotkey(L"Ctrl+Shift+Alt+Win", L"F9");
	const Hotkey roundTrip = parseHotkey(formatModifiers(origin.mods), formatKey(origin.key));
	REQUIRE(roundTrip.mods == origin.mods);
	REQUIRE(roundTrip.key == origin.key);
}

TEST_CASE("热键：设置页下标到位掩码")
{
	using clipvault::core::modifierBit;
	REQUIRE(modifierBit(0) == kModControl);
	REQUIRE(modifierBit(1) == kModShift);
	REQUIRE(modifierBit(2) == kModAlt);
	REQUIRE(modifierBit(3) == kModWin);
}

TEST_CASE("热键：下标越界返回 0")
{
	using clipvault::core::modifierBit;
	REQUIRE(modifierBit(-1) == 0u);
	REQUIRE(modifierBit(4) == 0u);
}

TEST_CASE("热键：主键网格下标到 VK")
{
	using clipvault::core::keyVk;
	REQUIRE(keyVk(0) == static_cast<unsigned int>('A'));
	REQUIRE(keyVk(25) == static_cast<unsigned int>('Z'));
	REQUIRE(keyVk(26) == static_cast<unsigned int>('0'));
	REQUIRE(keyVk(35) == static_cast<unsigned int>('9'));
	REQUIRE(keyVk(36) == 0x70u);   // F1
	REQUIRE(keyVk(47) == 0x7Bu);   // F12
}

TEST_CASE("热键：主键网格下标越界返回 0")
{
	using clipvault::core::keyVk;
	REQUIRE(keyVk(-1) == 0u);
	REQUIRE(keyVk(48) == 0u);
}
