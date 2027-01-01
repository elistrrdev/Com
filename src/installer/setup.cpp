#include "installer/setup.h"

#include "installer/http.h"
#include "shared/files.h"
#include "shared/payload.h"
#include "shared/resource_ids.h"
#include "shared/system.h"
#include "shared/version.h"

using Microsoft::WRL::ComPtr;

namespace {

std::string known_folder(REFKNOWNFOLDERID id) {
    PWSTR raw = nullptr;
    std::string out;
    if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_DEFAULT, nullptr, &raw))) {
        out = narrow(raw);
    }
    CoTaskMemFree(raw);
    return out;
}

std::string shortcut_path(REFKNOWNFOLDERID id, const wchar_t* env_var, const char* suffix) {
    std::string dir = known_folder(id);
    if (dir.empty() || !files::exists(dir)) {
        if (auto base = files::env(env_var)) {
            dir = *base + suffix;
        }
    }
    while (dir.ends_with('\\')) {
        dir.pop_back();
    }
    return dir + "\\" + version::SHORTCUT_NAME;
}

std::string hresult_text(HRESULT hr) {
    wchar_t buf[512];
    DWORD len = FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, static_cast<DWORD>(hr), 0, buf, 512, nullptr);
    char code[16];
    sprintf_s(code, "0x%08X", static_cast<unsigned>(hr));
    std::string msg(text::trim(narrow(std::wstring_view(buf, len))));
    return msg.empty() ? code : msg + " (" + code + ")";
}

bool launch_as_user(const std::wstring& exe, const std::wstring& dir) {
    ComPtr<IShellWindows> windows;
    if (FAILED(CoCreateInstance(CLSID_ShellWindows, nullptr, CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(&windows)))) {
        return false;
    }
    VARIANT location{};
    location.vt = VT_I4;
    location.lVal = CSIDL_DESKTOP;
    VARIANT empty{};
    long hwnd = 0;
    ComPtr<IDispatch> desktop;
    if (windows->FindWindowSW(&location, &empty, SWC_DESKTOP, &hwnd, SWFO_NEEDDISPATCH, &desktop) != S_OK) {
        return false;
    }
    ComPtr<IServiceProvider> services;
    ComPtr<IShellBrowser> browser;
    ComPtr<IShellView> view;
    ComPtr<IDispatch> background;
    ComPtr<IShellFolderViewDual> folder_view;
    ComPtr<IDispatch> application;
    ComPtr<IShellDispatch2> shell;
    if (FAILED(desktop.As(&services)) || FAILED(services->QueryService(SID_STopLevelBrowser, IID_PPV_ARGS(&browser)))
        || FAILED(browser->QueryActiveShellView(&view)) || FAILED(view->GetItemObject(SVGIO_BACKGROUND, IID_PPV_ARGS(&background)))
        || FAILED(background.As(&folder_view)) || FAILED(folder_view->get_Application(&application)) || FAILED(application.As(&shell))) {
        return false;
    }
    AllowSetForegroundWindow(ASFW_ANY);
    BSTR file = SysAllocString(exe.c_str());
    VARIANT folder{};
    folder.vt = VT_BSTR;
    folder.bstrVal = SysAllocString(dir.c_str());
    VARIANT show{};
    show.vt = VT_I4;
    show.lVal = SW_SHOWNORMAL;
    HRESULT hr = shell->ShellExecute(file, empty, folder, empty, show);
    VariantClear(&folder);
    SysFreeString(file);
    return SUCCEEDED(hr);
}

std::string old_shortcut(const std::string& lnk) {
    return files::join(files::parent(lnk).value_or(std::string()), version::OLD_SHORTCUT_NAME);
}

std::string create_shortcut(const std::string& lnk, const std::string& target, const std::string& dir) {
    if (auto parent = files::parent(lnk)) {
        files::create_dirs(*parent);
    }
    std::wstring target_w = wide(target);
    ComPtr<IShellLinkW> link;
    ComPtr<IPersistFile> file;
    HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link));
    if (FAILED(hr)) {
        return "CoCreateInstance ShellLink failed: " + hresult_text(hr);
    }
    if (FAILED(hr = link->SetPath(target_w.c_str()))) {
        return "SetPath failed: " + hresult_text(hr);
    }
    if (FAILED(hr = link->SetWorkingDirectory(wide(dir).c_str()))) {
        return "SetWorkingDirectory failed: " + hresult_text(hr);
    }
    if (FAILED(hr = link->SetIconLocation(target_w.c_str(), -IDI_LOGO))) {
        return "SetIconLocation failed: " + hresult_text(hr);
    }
    if (FAILED(hr = link->SetDescription(wide(version::APP_NAME).c_str()))) {
        return "SetDescription failed: " + hresult_text(hr);
    }
    if (FAILED(hr = link.As(&file))) {
        return "Query IPersistFile failed: " + hresult_text(hr);
    }
    if (FAILED(hr = file->Save(wide(lnk).c_str(), TRUE))) {
        return "Save " + lnk + " failed: " + hresult_text(hr);
    }
    return files::exists(lnk) ? std::string() : "Shortcut file not found after save: " + lnk;
}

std::vector<DWORD> com_processes() {
    std::vector<DWORD> out;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) {
        return out;
    }
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe)) {
        if (text::iequals(narrow(pe.szExeFile), version::EXE_NAME)) {
            out.push_back(pe.th32ProcessID);
        }
    }
    CloseHandle(snap);
    return out;
}

class RegistryKey {
public:
    explicit RegistryKey(const char* subkey) {
        if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, wide(subkey).c_str(), 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_WRITE | KEY_WOW64_64KEY, nullptr, &key_, nullptr) != ERROR_SUCCESS) {
            key_ = nullptr;
        }
    }
    RegistryKey(const RegistryKey&) = delete;
    RegistryKey& operator=(const RegistryKey&) = delete;
    ~RegistryKey() {
        if (key_) {
            RegCloseKey(key_);
        }
    }

    void set(const char* name, const std::string& val) const {
        std::wstring v = wide(val);
        write(name, REG_SZ, v.c_str(), (v.size() + 1) * sizeof(wchar_t));
    }

    void set(const char* name, DWORD val) const { write(name, REG_DWORD, &val, sizeof(val)); }

private:
    void write(const char* name, DWORD type, const void* data, size_t size) const {
        if (key_) {
            RegSetValueExW(key_, wide(name).c_str(), 0, type, static_cast<const BYTE*>(data), static_cast<DWORD>(size));
        }
    }

    HKEY key_ = nullptr;
};

void register_app(const std::string& dir, const std::string& exe_path, const std::string& uninstall_path, size_t exe_size) {
    RegistryKey uninstall(version::UNINSTALL_REG_KEY);
    uninstall.set("DisplayName", std::string(version::APP_NAME));
    uninstall.set("DisplayVersion", std::string(version::APP_VERSION));
    uninstall.set("Publisher", std::string(version::PUBLISHER));
    uninstall.set("DisplayIcon", exe_path + ",0");
    uninstall.set("InstallLocation", dir);
    uninstall.set("UninstallString", "\"" + uninstall_path + "\"");
    uninstall.set("QuietUninstallString", "\"" + uninstall_path + "\"");
    uninstall.set("URLInfoAbout", std::string(version::REPO_URL));
    uninstall.set("HelpLink", std::string(version::REPO_URL));
    uninstall.set("EstimatedSize", static_cast<DWORD>(exe_size * 2 / 1024));
    uninstall.set("NoModify", 1u);
    uninstall.set("NoRepair", 1u);
    RegistryKey app(version::APP_REG_KEY);
    app.set("InstallPath", dir);
    app.set("Version", std::string(version::APP_VERSION));
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
}

bool write_with_retry(const std::string& path, const Bytes& data) {
    for (int i = 0; i < 20; ++i) {
        if (files::write(path, data) == ERROR_SUCCESS) {
            return true;
        }
        Sleep(150);
    }
    return false;
}

}

int message_box(HWND owner, const std::string& text, const char* caption, UINT flags) {
    return MessageBoxW(owner, wide(text).c_str(), wide(caption).c_str(), flags);
}

std::string default_install_dir() {
    std::string existing = registry::read_sz(HKEY_LOCAL_MACHINE, version::APP_REG_KEY, "InstallPath", RRF_SUBKEY_WOW6464KEY);
    return existing.empty() ? known_folder(FOLDERID_ProgramFiles) + "\\" + version::INSTALL_DIR_NAME : existing;
}

std::string start_menu_shortcut() {
    return shortcut_path(FOLDERID_CommonPrograms, L"ProgramData", "\\Microsoft\\Windows\\Start Menu\\Programs");
}

std::string desktop_shortcut() {
    return shortcut_path(FOLDERID_PublicDesktop, L"PUBLIC", "\\Desktop");
}

bool has_shortcut(const std::string& lnk) {
    return files::exists(lnk) || files::exists(old_shortcut(lnk));
}

void remove_shortcut(const std::string& lnk) {
    files::remove(lnk);
    files::remove(old_shortcut(lnk));
}

bool close_com(HWND owner, bool update_mode, uint32_t update_pid) {
    if (update_mode && update_pid != 0) {
        if (HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, update_pid)) {
            WaitForSingleObject(h, 15000);
            CloseHandle(h);
        }
    }
    for (int attempt = 0;; ++attempt) {
        auto pids = com_processes();
        if (pids.empty()) {
            return true;
        }
        if (update_mode) {
            if (attempt >= 3) {
                return false;
            }
        } else if (message_box(owner, "Com is currently running.\n\nClick OK to close Com and continue, or Cancel to stop.", TITLE, MB_OKCANCEL | MB_ICONWARNING) != IDOK) {
            return false;
        }
        for (DWORD pid : pids) {
            if (HANDLE h = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pid)) {
                TerminateProcess(h, 0);
                WaitForSingleObject(h, 5000);
                CloseHandle(h);
            }
        }
    }
}

void launch_com(const std::string& dir) {
    std::wstring exe = wide(dir + "\\" + version::EXE_NAME);
    std::wstring folder = wide(dir);
    if (!launch_as_user(exe, folder)) {
        ShellExecuteW(nullptr, L"open", exe.c_str(), nullptr, folder.c_str(), SW_SHOWNORMAL);
    }
}

bool start_process(const std::string& exe, const std::string& command_line, DWORD flags) {
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::wstring cmd = wide(command_line);
    if (!CreateProcessW(wide(exe).c_str(), cmd.data(), nullptr, nullptr, FALSE, flags, nullptr, nullptr, &si, &pi)) {
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

std::string run_install(const InstallJob& job, HWND owner, const ProgressFn& progress) {
    progress(job.update_mode ? "Waiting for Com to close..." : "Checking for a running Com...", 5);
    if (!close_com(owner, job.update_mode, job.update_pid)) {
        return "Setup was cancelled because Com is still running.";
    }

    std::string license = job.license_text;
    if (license.empty()) {
        progress("Fetching latest LICENSE from GitHub...", 10);
        auto fetched = fetch_license();
        if (!fetched) {
            return "Could not fetch LICENSE from GitHub:\n" + fetched.error;
        }
        license = std::move(*fetched);
    }

    progress("Create folder: " + job.dir, 18);
    if (files::create_dirs(job.dir) != ERROR_SUCCESS) {
        return "Could not create the folder:\n" + job.dir;
    }

    auto packed = load_resource(IDR_PAYLOAD);
    if (packed.empty()) {
        return "Embedded payload could not be loaded.";
    }
    auto exe = payload::unpack(packed);
    if (!exe) {
        return "Embedded payload could not be unpacked.";
    }

    std::string exe_path = job.dir + "\\" + version::EXE_NAME;
    progress(std::string("Extract: ") + version::EXE_NAME, 38);
    if (!write_with_retry(exe_path, *exe)) {
        return "Could not write:\n" + exe_path;
    }

    std::string uninstall_path = job.dir + "\\" + version::UNINSTALL_EXE_NAME;
    progress("Create uninstaller: uninstall.exe", 60);
    if (!files::copy(files::self_exe(), uninstall_path)) {
        return "Could not write:\n" + uninstall_path;
    }

    std::string license_path = job.dir + "\\LICENSE.txt";
    progress("Save latest LICENSE.txt", 70);
    if (files::write(license_path, license) != ERROR_SUCCESS) {
        return "Could not write:\n" + license_path;
    }

    auto apply_shortcut = [&](bool wanted, const std::string& lnk, const char* label, int percent) {
        if (!wanted) {
            remove_shortcut(lnk);
            return;
        }
        progress(label + lnk, percent);
        std::string err = create_shortcut(lnk, exe_path, job.dir);
        if (!err.empty()) {
            progress("Warning: " + err, percent + 2);
        } else {
            files::remove(old_shortcut(lnk));
        }
    };
    apply_shortcut(job.start_menu, start_menu_shortcut(), "Create Start Menu shortcut: ", 80);
    apply_shortcut(job.desktop, desktop_shortcut(), "Create Desktop shortcut: ", 85);

    progress("Register Com in Apps and Features", 92);
    register_app(job.dir, exe_path, uninstall_path, exe->size());
    progress("Completed", 100);
    return {};
}