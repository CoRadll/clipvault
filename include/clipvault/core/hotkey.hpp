#pragma once

#include <string>

namespace clipvault::core
{
    // Win32 修饰键位掩码。值必须和 windows.h 的 MOD_* 一致，
    // 但 core 不 include windows.h，所以在这里定义一份。
    inline constexpr unsigned int kModAlt = 0x0001;
    inline constexpr unsigned int kModControl = 0x0002;
    inline constexpr unsigned int kModShift = 0x0004;
    inline constexpr unsigned int kModWin = 0x0008;

    // 默认热键：Ctrl + Alt + V，和 M1 以来一直用的组合一致
    inline constexpr unsigned int kDefaultMods = kModControl | kModAlt;
    inline constexpr unsigned int kDefaultKey = 'V';

    struct Hotkey
    {
        unsigned int mods = kDefaultMods;
        unsigned int key = kDefaultKey;
    };

    // 从配置里的字符串解析组合键。
    // 修饰键按 + 切分、大小写不敏感；识别不了的词跳过。
    // 一个修饰键都没识别出来，或主键无法识别时，回退默认（Ctrl+Alt+V）。
    Hotkey parseHotkey(const std::wstring& modifiers, const std::wstring& key);

    // 反向：给保存和界面显示用。修饰键固定按 Ctrl+Shift+Alt+Win 顺序输出
    std::wstring formatModifiers(unsigned int mods);
    std::wstring formatKey(unsigned int key);

    // 设置页修饰键按钮的下标 → 位掩码。
    // 顺序和界面的 settingsModifierLabel 一致：0 Ctrl、1 Shift、2 Alt、3 Win。
    // 越界返回 0。
    inline constexpr unsigned int modifierBit(int index)
    {
        constexpr unsigned int kBits[4] = { kModControl, kModShift, kModAlt, kModWin };
        return (index >= 0 && index < 4) ? kBits[index] : 0u;
    }

    // 设置页主键网格的下标 → 虚拟键码。
    // 顺序和界面的 settingsKeyLabel 一致：0–25 A–Z，26–35 0–9，36–47 F1–F12。
    // 越界返回 0。
    inline constexpr unsigned int keyVk(int index)
    {
        if (index >= 0 && index < 26)
            return static_cast<unsigned int>('A' + index);
        if (index >= 26 && index < 36)
            return static_cast<unsigned int>('0' + (index - 26));
        if (index >= 36 && index < 48)
            return 0x70u + static_cast<unsigned int>(index - 36);
        return 0u;
    }
}
