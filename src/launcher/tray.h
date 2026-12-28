#pragma once

inline constexpr UINT WM_TRAY_ICON = WM_APP + 10;

enum TrayCommand : UINT {
    CMD_HOME = 1001,
    CMD_SERVERS = 1002,
    CMD_SETTINGS = 1003,
    CMD_ABOUT = 1004,
    CMD_SHOW = 1005,
    CMD_QUIT = 1006,
};

class Tray {
public:
    explicit Tray(HWND hwnd);
    Tray(const Tray&) = delete;
    Tray& operator=(const Tray&) = delete;
    ~Tray();

    UINT taskbar_created_msg() const { return taskbar_msg_; }
    void restore();
    void show_menu() const;

private:
    NOTIFYICONDATAW icon_data() const;
    void add();

    HWND hwnd_;
    HICON icon_;
    UINT taskbar_msg_;
    bool visible_ = false;
};