#include "clipvault/core/hotkey.hpp"

#include <cstddef>

namespace clipvault::core
{
    namespace
    {
        std::wstring trim(const std::wstring& s)
        {
            std::size_t begin = 0;
            std::size_t end = s.size();
            while (begin < end && (s[begin] == L' ' || s[begin] == L'\t'))
                ++begin;
            while (end > begin && (s[end - 1] == L' ' || s[end - 1] == L'\t'))
                --end;
            return s.substr(begin, end - begin);
        }

        std::wstring toLower(std::wstring s)
        {
            for (auto& ch : s)
            {
                if (ch >= L'A' && ch <= L'Z')
                    ch = static_cast<wchar_t>(ch - L'A' + L'a');
            }
            return s;
        }

        // 主键字符串 → 虚拟键码。识别不了返回 0
        unsigned int parseKey(const std::wstring& text)
        {
            if (text.size() == 1)
            {
                const wchar_t ch = text[0];
                if (ch >= L'a' && ch <= L'z')
                    return static_cast<unsigned int>(ch - L'a' + L'A');
                if (ch >= L'0' && ch <= L'9')
                    return static_cast<unsigned int>(ch);
                return 0;
            }

            // F1 ~ F12
            if (text.size() >= 2 && text[0] == L'f')
            {
                int number = 0;
                for (std::size_t i = 1; i < text.size(); ++i)
                {
                    if (text[i] < L'0' || text[i] > L'9')
                        return 0;
                    number = number * 10 + static_cast<int>(text[i] - L'0');
                }
                if (number >= 1 && number <= 12)
                    return 0x70u + static_cast<unsigned int>(number - 1);
            }
            return 0;
        }
    }

    Hotkey parseHotkey(const std::wstring& modifiers, const std::wstring& key)
    {
        Hotkey result;

        // 修饰键按 + 切分，逐词匹配；不认识的词直接跳过
        unsigned int mods = 0;
        std::size_t start = 0;
        while (start <= modifiers.size())
        {
            const std::size_t plus = modifiers.find(L'+', start);
            const std::wstring token = toLower(trim(modifiers.substr(
                start, plus == std::wstring::npos ? std::wstring::npos : plus - start)));

            if (token == L"ctrl" || token == L"control")
                mods |= kModControl;
            else if (token == L"shift")
                mods |= kModShift;
            else if (token == L"alt")
                mods |= kModAlt;
            else if (token == L"win" || token == L"windows")
                mods |= kModWin;

            if (plus == std::wstring::npos)
                break;
            start = plus + 1;
        }

        // 一个都没认出来就保持默认；认出一部分就用认出的（没要求必须凑满）
        if (mods != 0)
            result.mods = mods;

        const unsigned int parsedKey = parseKey(toLower(trim(key)));
        if (parsedKey != 0)
            result.key = parsedKey;

        return result;
    }

    std::wstring formatModifiers(unsigned int mods)
    {
        std::wstring result;
        const auto append = [&result, mods](unsigned int bit, const wchar_t* name)
        {
            if ((mods & bit) == 0)
                return;
            if (!result.empty())
                result.push_back(L'+');
            result += name;
        };

        append(kModControl, L"Ctrl");
        append(kModShift, L"Shift");
        append(kModAlt, L"Alt");
        append(kModWin, L"Win");
        return result;
    }

    std::wstring formatKey(unsigned int key)
    {
        if (key >= static_cast<unsigned int>(L'A') && key <= static_cast<unsigned int>(L'Z'))
            return std::wstring(1, static_cast<wchar_t>(key));
        if (key >= static_cast<unsigned int>(L'0') && key <= static_cast<unsigned int>(L'9'))
            return std::wstring(1, static_cast<wchar_t>(key));
        if (key >= 0x70u && key <= 0x7Bu)
            return L"F" + std::to_wstring(key - 0x70u + 1);
        return L"?";
    }
}
