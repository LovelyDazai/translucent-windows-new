#pragma once
#include "config.h"

#include <string>

namespace tw
{
bool SaveConfigYaml(const std::wstring& path, const AppConfig& cfg, std::string* outErr = nullptr);
} // namespace tw
