#include "launcher/tray.h"

#include "launcher/icons.h"
#include "launcher/window.h"
#include "shared/resource_ids.h"
#include "shared/text.h"
#include "shared/version.h"

Tray::Tray(HWND hwnd)
    : hwnd_(hwnd),
      icon_(icons::create_from_png(IDR_LOGO, static_cast<uint32_t>(std::max(GetSystemMetrics(SM_CXSMICON), 16)))),
      taskbar_msg_(RegisterWindowMessageW(L"TaskbarCreated")) {
    sync_menu_theme();
    add();
}

Tray::~Tray() {
    if (visible_) {
        NOTIFYICONDATAW nid = icon_data();
        Shell_NotifyIconW(NIM_DELETE, &nid);
    }
    if (icon_) {
        DestroyIcon(icon_);
    }
}

NOTIFYICONDATAW Tray::icon_data() const {
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd_;
    nid.uID = 1;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = WM_TRAY_ICON;
    nid.hIcon = icon_;
    wcsncpy_s(nid.szTip, wide(version::APP_NAME).c_str(), _TRUNCATE);
    return nid;
}

void Tray::add() {
    if (!visible_) {
        NOTIFYICONDATAW nid = icon_data();
        visible_ = Shell_NotifyIconW(NIM_ADD, &nid) != 0;
    }
}

void Tray::restore() {
    visible_ = false;
    add();
}

void Tray::show_menu() const {
    sync_menu_theme();
    HMENU menu = CreatePopupMenu();
    if (!menu) {
        return;
    }
    AppendMenuW(menu, MF_STRING, CMD_HOME, L"Home");
    AppendMenuW(menu, MF_STRING, CMD_SERVERS, L"Servers");
    AppendMenuW(menu, MF_STRING, CMD_SETTINGS, L"Settings");
    AppendMenuW(menu, MF_STRING, CMD_ABOUT, L"About");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, CMD_SHOW, L"Show Launcher");
    AppendMenuW(menu, MF_STRING, CMD_QUIT, L"Quit Launcher\tCtrl+W");
    SetMenuDefaultItem(menu, CMD_SHOW, FALSE);

    POINT at{};
    GetCursorPos(&at);
    SetForegroundWindow(hwnd_);
    TrackPopupMenu(menu, TPM_LEFTALIGN | TPM_BOTTOMALIGN | TPM_RIGHTBUTTON, at.x, at.y, 0, hwnd_, nullptr);
    DestroyMenu(menu);
}