#include "installer/uninstall.h"

#include "installer/setup.h"
#include "shared/files.h"
#include "shared/paths.h"
#include "shared/system.h"
#include "shared/version.h"

namespace {

constexpr char CAPTION[] = "Com Uninstall";

void delete_file_retry(const std::string& path) {
    for (int i = 0; i < 20; ++i) {
        SetFileAttributesW(files::native(path).c_str(), FILE_ATTRIBUTE_NORMAL);
        if (files::remove(path) || !files::exists(path)) {
            return;
        }
        Sleep(150);
    }
}

}

int run_uninstaller(const std::string& dir) {
    if (message_box(nullptr, "Are you sure you want to completely remove Com and all of its components?", CAPTION, MB_YESNO | MB_ICONQUESTION) != IDYES) {
        return 1;
    }
    if (!close_com(nullptr, false, 0)) {
        return 1;
    }
    for (const char* name : {version::EXE_NAME, version::UNINSTALL_EXE_NAME, "LICENSE.txt"}) {
        delete_file_retry(files::join(dir, name));
    }
    for (int i = 0; i < 10 && !files::remove_empty_dir(dir) && files::exists(dir); ++i) {
        Sleep(150);
    }
    remove_shortcut(start_menu_shortcut());
    remove_shortcut(desktop_shortcut());
    RegDeleteKeyExW(HKEY_LOCAL_MACHINE, wide(version::UNINSTALL_REG_KEY).c_str(), KEY_WOW64_64KEY, 0);
    RegDeleteKeyExW(HKEY_LOCAL_MACHINE, wide(version::APP_REG_KEY).c_str(), KEY_WOW64_64KEY, 0);

    RegDeleteTreeW(HKEY_CURRENT_USER, wide(version::URL_SCHEME_REG_KEY).c_str());
    registry::remove_value(HKEY_CURRENT_USER, version::RUN_REG_KEY, version::RUN_VALUE_NAME);

    std::string data = paths::data_root();
    if (files::exists(data)) {
        std::string question = "Do you also want to remove the Com user data?\n\nThis deletes saved settings, accounts, versions, worlds, and JRE in:\n" + data;
        if (message_box(nullptr, question, CAPTION, MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES) {
            files::remove_tree(data);
        }
    }
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    message_box(nullptr, "Com was successfully removed from your computer.", CAPTION, MB_OK | MB_ICONINFORMATION);
    return 0;
}

int start_uninstall() {
    std::string self = files::self_exe();
    std::string dir = registry::read_sz(HKEY_LOCAL_MACHINE, version::APP_REG_KEY, "InstallPath", RRF_SUBKEY_WOW6464KEY);
    if (dir.empty()) {
        dir = files::parent(self).value_or("");
    }
    std::string copy = files::join(files::temp_dir(), "Com-Uninstall-" + std::to_string(GetCurrentProcessId()) + ".exe");
    if (!files::copy(self, copy)) {
        return run_uninstaller(dir);
    }
    if (start_process(copy, "\"" + copy + "\" /uninstall-from \"" + dir + "\"", 0)) {
        return 0;
    }
    files::remove(copy);
    return run_uninstaller(dir);
}

void delete_self_soon(const std::string& path) {
    std::string cmd = files::env(L"SystemRoot").value_or("C:\\Windows") + "\\System32\\cmd.exe";
    start_process(cmd, "\"" + cmd + "\" /c ping 127.0.0.1 -n 3 >nul & del /f /q \"" + path + "\"", CREATE_NO_WINDOW);
    MoveFileExW(wide(path).c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
}