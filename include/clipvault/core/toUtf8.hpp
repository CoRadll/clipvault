#pragma once

#include <string>

namespace clipvault::core
{
    std::string toUtf8(const std::wstring& wide);
}