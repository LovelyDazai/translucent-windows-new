#pragma once
#include <string>

namespace tw
{
bool IsAutostartEnabled(std::wstring* outCmd = nullptr);
bool SetAutostartEnabled(bool enabled, const std::wstring& exePath, const std::wstring& configPath, std::string* outErr = nullptr);
} // namespace tw
