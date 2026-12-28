#include "launcher/process.h"

#include "shared/files.h"

namespace {

bool has_exe_suffix(std::string_view p) {
    return p.size() >= 4 && text::iequals(p.substr(p.size() - 4), ".exe");
}

bool is_batch(std::string_view p) {
    return p.size() >= 4 && (text::iequals(p.substr(p.size() - 4), ".bat") || text::iequals(p.substr(p.size() - 4), ".cmd"));
}

std::string system_dir() {
    wchar_t buf[MAX_PATH];
    UINT len = GetSystemDirectoryW(buf, MAX_PATH);
    return narrow(std::wstring_view(buf, std::min<UINT>(len, MAX_PATH - 1)));
}

std::string windows_dir() {
    wchar_t buf[MAX_PATH];
    UINT len = GetWindowsDirectoryW(buf, MAX_PATH);
    return narrow(std::wstring_view(buf, std::min<UINT>(len, MAX_PATH - 1)));
}

std::optional<std::string> resolve_program(const std::string& program) {
    if (program.find_first_of("\\/") != std::string::npos) {
        if (!has_exe_suffix(program) && files::is_file(program + ".exe")) {
            return program + ".exe";
        }
        return program;
    }
    std::string name = program.find('.') == std::string::npos ? program + ".exe" : program;
    std::vector<std::string> dirs = {files::parent(files::self_exe()).value_or(""), system_dir(), windows_dir()};
    std::string search = files::env(L"PATH").value_or("");
    size_t start = 0;
    while (start <= search.size()) {
        size_t end = std::min(search.find(';', start), search.size());
        dirs.push_back(text::replace_all(search.substr(start, end - start), "\"", ""));
        start = end + 1;
    }
    for (const std::string& dir : dirs) {
        std::string candidate = files::join(dir, name);
        if (!dir.empty() && files::is_file(candidate)) {
            return candidate;
        }
    }
    return std::nullopt;
}

void append_arg(std::string& cmd, const std::string& arg, bool force_quotes) {
    bool quote = force_quotes || arg.empty() || arg.find_first_of(" \t") != std::string::npos;
    if (quote) {
        cmd.push_back('"');
    }
    size_t slashes = 0;
    for (char c : arg) {
        if (c == '\\') {
            ++slashes;
        } else {
            if (c == '"') {
                cmd.append(slashes + 1, '\\');
            }
            slashes = 0;
        }
        cmd.push_back(c);
    }
    if (quote) {
        cmd.append(slashes, '\\');
        cmd.push_back('"');
    }
}

std::string batch_command_line(const std::string& script, const std::vector<std::string>& args) {
    std::string cmd = "cmd.exe /e:ON /v:OFF /d /c \"\"" + script + "\"";
    for (const std::string& arg : args) {
        cmd += " \"" + text::replace_all(text::replace_all(arg, "%", "%%cd:~,%"), "\"", "\"\"") + "\"";
    }
    return cmd + "\"";
}

std::wstring environment_block(const std::vector<std::pair<std::string, std::string>>& extra) {
    struct Less {
        bool operator()(const std::wstring& a, const std::wstring& b) const {
            return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_LESS_THAN;
        }
    };
    std::map<std::wstring, std::wstring, Less> vars;
    if (wchar_t* block = GetEnvironmentStringsW()) {
        for (const wchar_t* p = block; *p; p += wcslen(p) + 1) {
            std::wstring_view entry = p;
            size_t eq = entry.find(L'=', 1);
            if (eq != std::wstring_view::npos) {
                vars[std::wstring(entry.substr(0, eq))] = entry.substr(eq + 1);
            }
        }
        FreeEnvironmentStringsW(block);
    }
    for (const auto& [key, value] : extra) {
        vars[wide(key)] = wide(value);
    }
    std::wstring out;
    for (const auto& [key, value] : vars) {
        out += key + L"=" + value;
        out.push_back(L'\0');
    }
    out.push_back(L'\0');
    return out;
}

HANDLE open_inheritable(const std::wstring& path, DWORD access, DWORD disposition) {
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE h = CreateFileW(path.c_str(), access, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, &sa, disposition, FILE_ATTRIBUTE_NORMAL, nullptr);
    return h == INVALID_HANDLE_VALUE ? nullptr : h;
}

}

Result<HANDLE> spawn_process(const ProcessSpec& spec) {
    using R = Result<HANDLE>;
    auto program = resolve_program(spec.program);
    if (!program) {
        return R::fail("program not found");
    }
    std::string cmd;
    std::string exe = *program;
    if (is_batch(*program)) {
        exe = files::join(system_dir(), "cmd.exe");
        cmd = batch_command_line(*program, spec.args);
    } else {
        append_arg(cmd, spec.program, true);
        for (const std::string& arg : spec.args) {
            cmd.push_back(' ');
            append_arg(cmd, arg, false);
        }
    }

    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof(si);
    HANDLE in = nullptr;
    HANDLE out = nullptr;
    HANDLE handles[2] = {};
    Bytes attributes;
    if (spec.redirect) {
        in = open_inheritable(L"NUL", GENERIC_READ, OPEN_EXISTING);
        if (!spec.output_file.empty()) {
            out = open_inheritable(files::native(spec.output_file), GENERIC_WRITE, CREATE_ALWAYS);
        }
        if (!out) {
            out = open_inheritable(L"NUL", GENERIC_WRITE, OPEN_EXISTING);
        }
        si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        si.StartupInfo.hStdInput = in;
        si.StartupInfo.hStdOutput = out;
        si.StartupInfo.hStdError = out;
        handles[0] = in;
        handles[1] = out;
        SIZE_T size = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
        attributes.resize(size);
        auto list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributes.data());
        if (in && out && InitializeProcThreadAttributeList(list, 1, 0, &size)) {
            UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles, sizeof(handles), nullptr, nullptr);
            si.lpAttributeList = list;
        }
    }

    std::wstring env = spec.env.empty() ? std::wstring() : environment_block(spec.env);
    std::wstring cmd_w = wide(cmd);
    std::wstring cwd = wide(spec.cwd);
    PROCESS_INFORMATION pi{};
    BOOL ok = CreateProcessW(
        wide(exe).c_str(),
        cmd_w.data(),
        nullptr,
        nullptr,
        spec.redirect,
        spec.flags | CREATE_UNICODE_ENVIRONMENT | EXTENDED_STARTUPINFO_PRESENT,
        env.empty() ? nullptr : env.data(),
        cwd.empty() ? nullptr : cwd.c_str(),
        &si.StartupInfo,
        &pi);
    DWORD err = GetLastError();

    if (si.lpAttributeList) {
        DeleteProcThreadAttributeList(si.lpAttributeList);
    }
    for (HANDLE h : {in, out}) {
        if (h) {
            CloseHandle(h);
        }
    }
    if (!ok) {
        return R::fail(files::os_error(err));
    }
    CloseHandle(pi.hThread);
    return pi.hProcess;
}

DWORD wait_process(HANDLE process) {
    WaitForSingleObject(process, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(process, &code);
    CloseHandle(process);
    return code;
}