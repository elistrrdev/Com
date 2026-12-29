#include "shared/files.h"

namespace files {

namespace {

bool is_sep(char c) {
    return c == '\\' || c == '/';
}

DWORD attributes(std::string_view path) {
    return path.empty() ? INVALID_FILE_ATTRIBUTES : GetFileAttributesW(native(path).c_str());
}

size_t root_length(std::string_view path) {
    if (path.size() >= 3 && path[1] == ':' && is_sep(path[2])) {
        return 3;
    }
    if (path.size() >= 2 && is_sep(path[0]) && is_sep(path[1])) {
        size_t host = path.find_first_of("\\/", 2);
        if (host == std::string_view::npos) {
            return path.size();
        }
        size_t share = path.find_first_of("\\/", host + 1);
        return share == std::string_view::npos ? path.size() : share + 1;
    }
    if (path.size() >= 2 && path[1] == ':') {
        return 2;
    }
    return !path.empty() && is_sep(path[0]) ? 1 : 0;
}

bool force_delete(const std::wstring& path, bool dir) {
    auto attempt = [&] { return dir ? RemoveDirectoryW(path.c_str()) : DeleteFileW(path.c_str()); };
    if (attempt()) {
        return true;
    }
    if (GetLastError() != ERROR_ACCESS_DENIED) {
        return false;
    }
    DWORD attr = GetFileAttributesW(path.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_READONLY)) {
        return false;
    }
    SetFileAttributesW(path.c_str(), attr & ~static_cast<DWORD>(FILE_ATTRIBUTE_READONLY));
    return attempt();
}

void remove_tree_native(const std::wstring& path) {
    WIN32_FIND_DATAW fd;
    HANDLE find = FindFirstFileW((path + L"\\*").c_str(), &fd);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            std::wstring_view name = fd.cFileName;
            if (name == L"." || name == L"..") {
                continue;
            }
            std::wstring child = path + L"\\" + fd.cFileName;
            bool dir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            bool link = (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
            if (dir && !link) {
                remove_tree_native(child);
            } else {
                force_delete(child, dir);
            }
        } while (FindNextFileW(find, &fd));
        FindClose(find);
    }
    force_delete(path, true);
}

}

std::wstring native(std::string_view path) {
    std::wstring w = wide(path);
    if (w.size() < 240 || !is_absolute(path) || w.starts_with(L"\\\\?\\")) {
        return w;
    }
    std::replace(w.begin(), w.end(), L'/', L'\\');
    return w.starts_with(L"\\\\") ? L"\\\\?\\UNC\\" + w.substr(2) : L"\\\\?\\" + w;
}

std::string os_error(DWORD code) {
    wchar_t buf[512];
    DWORD len = FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, code, 0, buf, 512, nullptr);
    std::string msg(text::trim(narrow(std::wstring_view(buf, len))));
    return (msg.empty() ? "OS Error" : msg) + " (os error " + std::to_string(code) + ")";
}

std::string join(std::string_view a, std::string_view b) {
    std::string out(a);
    if (!out.empty() && !is_sep(out.back())) {
        out.push_back('\\');
    }
    out.append(b);
    return out;
}

std::optional<std::string> parent(std::string_view path) {
    size_t root = root_length(path);
    size_t end = path.size();
    while (end > root && is_sep(path[end - 1])) {
        --end;
    }
    if (end <= root) {
        return std::nullopt;
    }
    while (end > root && !is_sep(path[end - 1])) {
        --end;
    }
    while (end > root && is_sep(path[end - 1])) {
        --end;
    }
    return std::string(path.substr(0, end));
}

std::string file_name(std::string_view path) {
    size_t root = root_length(path);
    size_t end = path.size();
    while (end > root && is_sep(path[end - 1])) {
        --end;
    }
    size_t start = end;
    while (start > root && !is_sep(path[start - 1])) {
        --start;
    }
    return std::string(path.substr(start, end - start));
}

bool is_absolute(std::string_view path) {
    bool drive = path.size() >= 3 && path[1] == ':' && is_sep(path[2]);
    bool unc = path.size() >= 3 && is_sep(path[0]) && is_sep(path[1]) && !is_sep(path[2]);
    return drive || unc;
}

std::vector<std::string> ancestor_dirs(std::string_view path, size_t max) {
    std::vector<std::string> out;
    auto cur = parent(path);
    while (cur && out.size() < max) {
        out.push_back(*cur);
        cur = parent(*cur);
    }
    return out;
}

bool exists(std::string_view path) {
    return attributes(path) != INVALID_FILE_ATTRIBUTES;
}

bool is_file(std::string_view path) {
    DWORD a = attributes(path);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

bool is_dir(std::string_view path) {
    DWORD a = attributes(path);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

uint64_t modified_time(std::string_view path) {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(native(path).c_str(), GetFileExInfoStandard, &data)) {
        return 0;
    }
    return (static_cast<uint64_t>(data.ftLastWriteTime.dwHighDateTime) << 32) | data.ftLastWriteTime.dwLowDateTime;
}

DWORD create_dirs(std::string_view path) {
    if (path.empty() || is_dir(path)) {
        return ERROR_SUCCESS;
    }
    if (auto up = parent(path)) {
        if (DWORD err = create_dirs(*up)) {
            return err;
        }
    }
    if (CreateDirectoryW(native(path).c_str(), nullptr)) {
        return ERROR_SUCCESS;
    }
    DWORD err = GetLastError();
    return is_dir(path) ? ERROR_SUCCESS : err;
}

std::optional<Bytes> read(std::string_view path) {
    HANDLE f = CreateFileW(native(path).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        return std::nullopt;
    }
    LARGE_INTEGER size{};
    bool ok = GetFileSizeEx(f, &size) != 0;
    Bytes out(ok ? static_cast<size_t>(size.QuadPart) : 0);
    size_t done = 0;
    while (ok && done < out.size()) {
        DWORD got = 0;
        DWORD want = static_cast<DWORD>(std::min<size_t>(out.size() - done, 1u << 30));
        ok = ReadFile(f, out.data() + done, want, &got, nullptr) != 0;
        if (got == 0) {
            break;
        }
        done += got;
    }
    CloseHandle(f);
    if (!ok) {
        return std::nullopt;
    }
    out.resize(done);
    return out;
}

std::optional<std::string> read_text(std::string_view path) {
    auto raw = read(path);
    if (!raw) {
        return std::nullopt;
    }
    return std::string(raw->begin(), raw->end());
}

DWORD write(std::string_view path, const void* data, size_t len) {
    HANDLE f = CreateFileW(native(path).c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        return GetLastError();
    }
    const uint8_t* p = static_cast<const uint8_t*>(data);
    DWORD err = ERROR_SUCCESS;
    while (len > 0) {
        DWORD put = 0;
        DWORD want = static_cast<DWORD>(std::min<size_t>(len, 1u << 30));
        if (!WriteFile(f, p, want, &put, nullptr) || put == 0) {
            err = GetLastError();
            err = err ? err : ERROR_WRITE_FAULT;
            break;
        }
        p += put;
        len -= put;
    }
    CloseHandle(f);
    return err;
}

DWORD write(std::string_view path, const Bytes& data) {
    return write(path, data.data(), data.size());
}

DWORD write(std::string_view path, std::string_view data) {
    return write(path, data.data(), data.size());
}

bool write_atomic(std::string_view path, std::string_view data) {
    std::string temp = std::string(path) + ".tmp";
    if (write(temp, data) == ERROR_SUCCESS && rename(temp, path)) {
        return true;
    }
    remove(temp);
    return false;
}

bool write_atomic(std::string_view path, const Bytes& data) {
    return write_atomic(path, std::string_view(reinterpret_cast<const char*>(data.data()), data.size()));
}

bool copy(std::string_view from, std::string_view to) {
    return CopyFileW(native(from).c_str(), native(to).c_str(), FALSE) != 0;
}

bool rename(std::string_view from, std::string_view to) {
    return MoveFileExW(native(from).c_str(), native(to).c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
}

bool remove(std::string_view path) {
    return force_delete(native(path), false);
}

bool remove_empty_dir(std::string_view path) {
    return RemoveDirectoryW(native(path).c_str()) != 0;
}

void remove_tree(std::string_view path) {
    DWORD attr = attributes(path);
    if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY)) {
        return;
    }
    std::wstring w = native(path);
    if (attr & FILE_ATTRIBUTE_REPARSE_POINT) {
        RemoveDirectoryW(w.c_str());
        return;
    }
    if (is_absolute(path) && !w.starts_with(L"\\\\")) {
        std::replace(w.begin(), w.end(), L'/', L'\\');
        w = L"\\\\?\\" + w;
    }
    remove_tree_native(w);
}

std::optional<std::string> env(const wchar_t* name) {
    DWORD len = GetEnvironmentVariableW(name, nullptr, 0);
    if (len == 0) {
        return std::nullopt;
    }
    std::wstring buf(len, L'\0');
    DWORD got = GetEnvironmentVariableW(name, buf.data(), len);
    buf.resize(std::min(got, len));
    return narrow(buf);
}

std::string temp_dir() {
    wchar_t buf[MAX_PATH + 2];
    DWORD len = GetTempPathW(MAX_PATH + 2, buf);
    return narrow(std::wstring_view(buf, std::min<DWORD>(len, MAX_PATH + 1)));
}

std::string self_exe() {
    std::wstring buf(260, L'\0');
    while (true) {
        DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
        if (n < buf.size()) {
            buf.resize(n);
            return narrow(buf);
        }
        buf.resize(buf.size() * 2);
    }
}

}