#include "clipvault/core/toUtf8.hpp"

namespace clipvault::core
{
    std::string toUtf8(const std::wstring& wide)
    {
        const char16_t badData = 0xFFFD;
        std::string utf8 = "";
        auto emit = [&utf8](unsigned int cp)
        {
            utf8.push_back(static_cast<char>(static_cast<unsigned char>(cp)));
        };

        if(wide.empty())
            return "";
        
        for(size_t i = 0; i < wide.size(); i++)
        {
            char32_t cp = static_cast<char16_t>(wide[i]);
            if(cp >= 0xD800 && cp <= 0xDBFF)
            {
                if(i + 1 < wide.size())
                {
                    char16_t lo = static_cast<char16_t>(wide[i + 1]);
                    if(lo >= 0xDC00 && lo <= 0xDFFF)
                    {
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        i++;
                    }
                    else
                        cp = badData;
                }
                else
                    cp = badData;
            }
            else if(cp >= 0xDC00 && cp <= 0xDFFF)
                cp = badData;
            else; //普通码元不动
            
            if (cp < 0x80)
                emit(cp);
            else if(cp < 0x800)
            {
                emit(0xC0 | (cp >> 6));
                emit(0x80 | (cp & 0x3F));
            }
            else if (cp < 0x10000)
            {
                emit(0xE0 | (cp >> 12));
                emit(0x80 | ((cp >> 6) & 0x3F));
                emit(0x80 | (cp & 0x3F));
            }
            else
            {
                emit(0xF0 | (cp >> 18));
                emit(0x80 | ((cp >> 12) & 0x3F));
                emit(0x80 | ((cp >> 6) & 0x3F));
                emit(0x80 | (cp & 0x3F));
            }
        }
        return utf8;
    }
}