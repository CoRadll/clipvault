#pragma once

#include <string>

#include <windows.h>

namespace clipvault::platform::win32
{
struct AppConfig
{
    int  windowX = -1;   
    int  windowY = -1;
    std::wstring hotkeyMods = L"Ctrl+Alt";
    std::wstring hotkeyKey  = L"V";
};

// 文件不存在、缺字段 → 回退默认值；值非法时按 API 的返回值处理，不额外校验
AppConfig loadConfig(const std::wstring& path);

// 写失败返回 false，调用方打日志，不弹框
bool saveConfig(const std::wstring& path, const AppConfig& config);
}
