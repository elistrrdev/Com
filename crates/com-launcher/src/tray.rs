use com_shared::version;
use windows::core::PCWSTR;
use windows::Win32::Foundation::{HWND, POINT};
use windows::Win32::System::LibraryLoader::GetModuleHandleW;
use windows::Win32::UI::Shell::{
    Shell_NotifyIconW, NIF_ICON, NIF_MESSAGE, NIF_TIP, NIM_ADD, NIM_DELETE, NOTIFYICONDATAW,
};
use windows::Win32::UI::WindowsAndMessaging::{
    AppendMenuW, CreatePopupMenu, DestroyIcon, DestroyMenu, GetCursorPos, LoadImageW,
    RegisterWindowMessageW, SetForegroundWindow, SetMenuDefaultItem, TrackPopupMenu,
    HICON, IMAGE_ICON, LR_DEFAULTCOLOR, MF_SEPARATOR, MF_STRING, TPM_BOTTOMALIGN, TPM_LEFTALIGN,
    TPM_RIGHTBUTTON, WM_APP,
};

use crate::win::{sync_menu_theme, wide};

pub const WM_TRAY_ICON: u32 = WM_APP + 10;
pub const TRAY_ID: u32 = 1;

pub const CMD_HOME: usize = 1001;
pub const CMD_SERVERS: usize = 1002;
pub const CMD_SETTINGS: usize = 1003;
pub const CMD_ABOUT: usize = 1004;
pub const CMD_SHOW: usize = 1005;
pub const CMD_QUIT: usize = 1006;

pub struct Tray {
    hwnd: HWND,
    icon: HICON,
    visible: bool,
    taskbar_msg: u32,
}

impl Tray {
    pub fn new(hwnd: HWND) -> Self {
        let hinst = unsafe { GetModuleHandleW(None).unwrap_or_default() };
        let icon = unsafe {
            LoadImageW(hinst, PCWSTR(2 as *const u16), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR)
                .map(|h| HICON(h.0))
                .unwrap_or_default()
        };
        let msg_name = wide("TaskbarCreated");
        let taskbar_msg = unsafe { RegisterWindowMessageW(PCWSTR(msg_name.as_ptr())) };
        sync_menu_theme();
        let mut tray = Self {
            hwnd,
            icon,
            visible: false,
            taskbar_msg,
        };
        tray.add();
        tray
    }

    pub fn taskbar_created_msg(&self) -> u32 {
        self.taskbar_msg
    }

    fn make_nid(&self) -> NOTIFYICONDATAW {
        let mut nid = NOTIFYICONDATAW::default();
        nid.cbSize = std::mem::size_of::<NOTIFYICONDATAW>() as u32;
        nid.hWnd = self.hwnd;
        nid.uID = TRAY_ID;
        nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
        nid.uCallbackMessage = WM_TRAY_ICON;
        nid.hIcon = self.icon;
        let tip = wide(version::APP_NAME);
        let len = tip.len().min(nid.szTip.len());
        nid.szTip[..len].copy_from_slice(&tip[..len]);
        nid
    }

    pub fn add(&mut self) {
        if self.visible {
            return;
        }
        let nid = self.make_nid();
        if unsafe { Shell_NotifyIconW(NIM_ADD, &nid) }.as_bool() {
            self.visible = true;
        }
    }

    pub fn restore(&mut self) {
        self.visible = false;
        self.add();
    }

    pub fn remove(&mut self) {
        if !self.visible {
            return;
        }
        let nid = self.make_nid();
        let _ = unsafe { Shell_NotifyIconW(NIM_DELETE, &nid) };
        self.visible = false;
    }

    pub fn show_menu(&self) {
        sync_menu_theme();
        let Ok(menu) = (unsafe { CreatePopupMenu() }) else {
            return;
        };
        let add = |id: usize, text: &str| {
            let w = wide(text);
            let _ = unsafe { AppendMenuW(menu, MF_STRING, id, PCWSTR(w.as_ptr())) };
        };
        add(CMD_HOME, "Home");
        add(CMD_SERVERS, "Servers");
        add(CMD_SETTINGS, "Settings");
        add(CMD_ABOUT, "About");
        let _ = unsafe { AppendMenuW(menu, MF_SEPARATOR, 0, PCWSTR::null()) };
        add(CMD_SHOW, "Show Launcher");
        add(CMD_QUIT, "Quit Launcher\tCtrl+W");
        let _ = unsafe { SetMenuDefaultItem(menu, CMD_SHOW as u32, 0) };

        let mut pt = POINT::default();
        let _ = unsafe { GetCursorPos(&mut pt) };
        let _ = unsafe { SetForegroundWindow(self.hwnd) };
        let _ = unsafe {
            TrackPopupMenu(
                menu,
                TPM_LEFTALIGN | TPM_BOTTOMALIGN | TPM_RIGHTBUTTON,
                pt.x,
                pt.y,
                0,
                self.hwnd,
                None,
            )
        };
        let _ = unsafe { DestroyMenu(menu) };
    }
}

impl Drop for Tray {
    fn drop(&mut self) {
        self.remove();
        if !self.icon.is_invalid() {
            let _ = unsafe { DestroyIcon(self.icon) };
        }
    }
}