#include "autostart.h"
#include "common.h"

#include <vector>

namespace tw
{
namespace
{
constexpr wchar_t kRunKeyPath[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValueName[] = L"TranslucentWindowsNew";

std::string FormatWinError(const char* action, LSTATUS err)
{
    return std::string(action) + " failed (code " + std::to_string(err) + ").";
}
} // namespace

bool IsAutostartEnabled(std::wstring* outCmd)
{
    if (outCmd) outCmd->clear();

    HKEY hKey = nullptr;
    LSTATUS st = RegOpenKeyExW(HKEY_CURRENT_USER, kRunKeyPath, 0, KEY_QUERY_VALUE, &hKey);
    if (st != ERROR_SUCCESS) return false;

    DWORD type = 0;
    DWORD cb = 0;
    st = RegQueryValueExW(hKey, kRunValueName, nullptr, &type, nullptr, &cb);
    if (st != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ) || cb < sizeof(wchar_t))
    {
        RegCloseKey(hKey);
        return false;
    }

    std::vector<wchar_t> buf(cb / sizeof(wchar_t) + 2, L'\0');
    DWORD readBytes = static_cast<DWORD>(buf.size() * sizeof(wchar_t));
    st = RegQueryValueExW(hKey, kRunValueName, nullptr, &type, reinterpret_cast<BYTE*>(buf.data()), &readBytes);
    RegCloseKey(hKey);

    if (st != ERROR_SUCCESS) return false;

    std::wstring val(buf.data());
    if (val.empty()) return false;
    if (outCmd) *outCmd = val;
    return true;
}

bool SetAutostartEnabled(bool enabled, const std::wstring& exePath, const std::wstring& configPath, std::string* outErr)
{
    if (outErr) outErr->clear();

    if (enabled)
    {
        if (exePath.empty())
        {
            if (outErr) *outErr = "Executable path is empty.";
            return false;
        }

        HKEY hKey = nullptr;
        LSTATUS st = RegCreateKeyExW(
            HKEY_CURRENT_USER,
            kRunKeyPath,
            0,
            nullptr,
            REG_OPTION_NON_VOLATILE,
            KEY_SET_VALUE,
            nullptr,
            &hKey,
            nullptr);
        if (st != ERROR_SUCCESS)
        {
            if (outErr) *outErr = FormatWinError("RegCreateKeyExW", st);
            return false;
        }

        std::wstring cmd = L"\"" + exePath + L"\" --config \"" + configPath + L"\" --background";
        DWORD bytes = static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t));
        st = RegSetValueExW(hKey, kRunValueName, 0, REG_SZ, reinterpret_cast<const BYTE*>(cmd.c_str()), bytes);
        RegCloseKey(hKey);

        if (st != ERROR_SUCCESS)
        {
            if (outErr) *outErr = FormatWinError("RegSetValueExW", st);
            return false;
        }
        return true;
    }

    HKEY hKey = nullptr;
    LSTATUS st = RegOpenKeyExW(HKEY_CURRENT_USER, kRunKeyPath, 0, KEY_SET_VALUE, &hKey);
    if (st == ERROR_FILE_NOT_FOUND) return true;
    if (st != ERROR_SUCCESS)
    {
        if (outErr) *outErr = FormatWinError("RegOpenKeyExW", st);
        return false;
    }

    st = RegDeleteValueW(hKey, kRunValueName);
    RegCloseKey(hKey);
    if (st == ERROR_SUCCESS || st == ERROR_FILE_NOT_FOUND) return true;

    if (outErr) *outErr = FormatWinError("RegDeleteValueW", st);
    return false;
}
} // namespace tw
