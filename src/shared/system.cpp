#include "shared/system.h"

#include "shared/text.h"

namespace registry {

std::string read_sz(HKEY root, const char* subkey, const char* name, DWORD extra_flags) {
    wchar_t buf[520];
    DWORD size = sizeof(buf);
    LSTATUS res = RegGetValueW(root, wide(subkey).c_str(), wide(name).c_str(), RRF_RT_REG_SZ | extra_flags, nullptr, buf, &size);
    if (res != ERROR_SUCCESS || size < 2) {
        return {};
    }
    return narrow(std::wstring_view(buf, size / 2 - 1));
}

std::optional<uint32_t> read_u32(HKEY root, const char* subkey, const char* name) {
    DWORD val = 0;
    DWORD size = sizeof(val);
    if (RegGetValueW(root, wide(subkey).c_str(), wide(name).c_str(), RRF_RT_REG_DWORD, nullptr, &val, &size) != ERROR_SUCCESS) {
        return std::nullopt;
    }
    return val;
}

void write_sz(HKEY root, const char* subkey, const char* name, const std::string& value) {
    std::wstring v = wide(value);
    DWORD size = static_cast<DWORD>((v.size() + 1) * sizeof(wchar_t));
    RegSetKeyValueW(root, wide(subkey).c_str(), wide(name).c_str(), REG_SZ, v.c_str(), size);
}

void remove_value(HKEY root, const char* subkey, const char* name) {
    RegDeleteKeyValueW(root, wide(subkey).c_str(), wide(name).c_str());
}

}

std::span<const uint8_t> load_resource(int id) {
    HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
    HGLOBAL mem = res ? LoadResource(nullptr, res) : nullptr;
    const void* ptr = mem ? LockResource(mem) : nullptr;
    if (!ptr) {
        return {};
    }
    return {static_cast<const uint8_t*>(ptr), SizeofResource(nullptr, res)};
}

bool system_uses_dark_mode() {
    auto light = registry::read_u32(HKEY_CURRENT_USER, "Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", "AppsUseLightTheme");
    if (!light) {
        return false;
    }
    HIGHCONTRASTW hc{sizeof(hc)};
    if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, hc.cbSize, &hc, 0) && (hc.dwFlags & HCF_HIGHCONTRASTON)) {
        return false;
    }
    return *light == 0;
}

HMODULE load_system_dll(const wchar_t* name) {
    return LoadLibraryExW(name, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
}