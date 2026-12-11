#include "clipvault/platform/win32/config.hpp"

namespace clipvault::platform::win32
{
    AppConfig loadConfig(const std::wstring& path)
    {
        DWORD attrs = GetFileAttributesW(path.c_str());
        if((attrs == INVALID_FILE_ATTRIBUTES))
            return AppConfig{-1, -1, L"Ctrl+Alt", L"V"};
        
        AppConfig config;
        wchar_t buffer[64]{};
        config.windowX = GetPrivateProfileIntW(L"window", L"x", -1, path.c_str());
        config.windowY = GetPrivateProfileIntW(L"window", L"y", -1, path.c_str());
        GetPrivateProfileStringW(L"hotkey", L"modifiers", L"Ctrl+Alt",buffer, 64, path.c_str());
        config.hotkeyMods = buffer;

        GetPrivateProfileStringW(L"hotkey", L"key", L"V", buffer, 64, path.c_str());
        config.hotkeyKey = buffer;

        return config;
    }

    bool saveConfig(const std::wstring& path, const AppConfig& config)
    {
        std::wstring str;
        bool ok = true;

        str = std::to_wstring(config.windowX);
        ok &= WritePrivateProfileStringW(L"window", L"x", str.c_str(), path.c_str()) != 0;
        str = std::to_wstring(config.windowY);
        ok &= WritePrivateProfileStringW(L"window", L"y", str.c_str(), path.c_str()) != 0;
        
        ok &= WritePrivateProfileStringW(L"hotkey", L"modifiers", config.hotkeyMods.c_str(), path.c_str()) != 0;
        ok &= WritePrivateProfileStringW(L"hotkey", L"key", config.hotkeyKey.c_str(), path.c_str()) != 0;
        return ok;
    }
}
