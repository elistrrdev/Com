#pragma once

inline constexpr char TITLE[] = "Com Setup";

struct InstallJob {
    std::string dir;
    bool start_menu = true;
    bool desktop = true;
    bool update_mode = false;
    uint32_t update_pid = 0;
    std::string license_text;
};

using ProgressFn = std::function<void(const std::string& text, int percent)>;

int message_box(HWND owner, const std::string& text, const char* caption, UINT flags);
std::string default_install_dir();
std::string start_menu_shortcut();
std::string desktop_shortcut();
bool has_shortcut(const std::string& lnk);
void remove_shortcut(const std::string& lnk);
bool close_com(HWND owner, bool update_mode, uint32_t update_pid);
void launch_com(const std::string& dir);
bool start_process(const std::string& exe, const std::string& command_line, DWORD flags);
std::string run_install(const InstallJob& job, HWND owner, const ProgressFn& progress);