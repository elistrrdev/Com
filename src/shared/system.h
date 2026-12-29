#pragma once

namespace registry {

std::string read_sz(HKEY root, const char* subkey, const char* name, DWORD extra_flags = 0);
std::optional<uint32_t> read_u32(HKEY root, const char* subkey, const char* name);
void write_sz(HKEY root, const char* subkey, const char* name, const std::string& value);
void remove_value(HKEY root, const char* subkey, const char* name);

}

std::span<const uint8_t> load_resource(int id);
bool system_uses_dark_mode();
HMODULE load_system_dll(const wchar_t* name);

template <class Fn>
Fn* proc_by_ordinal(HMODULE dll, WORD ordinal) {
    FARPROC p = dll ? GetProcAddress(dll, MAKEINTRESOURCEA(ordinal)) : nullptr;
    return reinterpret_cast<Fn*>(reinterpret_cast<void*>(p));
}