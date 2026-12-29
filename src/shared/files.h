#pragma once

#include "shared/text.h"

namespace files {

std::string os_error(DWORD code);

std::string join(std::string_view a, std::string_view b);
std::optional<std::string> parent(std::string_view path);
std::string file_name(std::string_view path);
bool is_absolute(std::string_view path);
std::vector<std::string> ancestor_dirs(std::string_view path, size_t max);

bool exists(std::string_view path);
bool is_file(std::string_view path);
bool is_dir(std::string_view path);

uint64_t modified_time(std::string_view path);

DWORD create_dirs(std::string_view path);
std::optional<Bytes> read(std::string_view path);
std::optional<std::string> read_text(std::string_view path);
DWORD write(std::string_view path, const void* data, size_t len);
DWORD write(std::string_view path, const Bytes& data);
DWORD write(std::string_view path, std::string_view data);
bool write_atomic(std::string_view path, std::string_view data);
bool write_atomic(std::string_view path, const Bytes& data);
bool copy(std::string_view from, std::string_view to);
bool rename(std::string_view from, std::string_view to);
bool remove(std::string_view path);
bool remove_empty_dir(std::string_view path);
void remove_tree(std::string_view path);

std::optional<std::string> env(const wchar_t* name);
std::string temp_dir();
std::string self_exe();
std::wstring native(std::string_view path);

}