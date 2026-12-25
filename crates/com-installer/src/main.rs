#![windows_subsystem = "windows"]

mod http;

use std::env;
use std::fs;
use std::path::{Path, PathBuf};
use std::ptr;
use std::sync::atomic::{AtomicPtr, Ordering};
use std::thread;

use com_shared::{colors, image_scale, paths, payload, version};
use windows::core::{Interface, PCSTR, PCWSTR, PWSTR};
use windows::Win32::Foundation::{CloseHandle, HWND, LPARAM, LRESULT, POINT, RECT, WPARAM};
use windows::Win32::Graphics::Dwm::DwmSetWindowAttribute;
use windows::Win32::Graphics::Gdi::{
    BeginPaint, BitBlt, CreateCompatibleBitmap, CreateCompatibleDC, CreateDIBSection,
    CreateFontIndirectW, CreateFontW, CreatePen, CreateSolidBrush, DeleteDC, DeleteObject,
    DrawFocusRect, DrawTextW, EndPaint, FillRect, GetDC, GetDeviceCaps, GetSysColor,
    GetTextExtentPoint32W, InvalidateRect, LineTo, MapWindowPoints, MoveToEx, RedrawWindow,
    ReleaseDC, SelectObject, SetBkColor, SetBkMode, SetTextColor, UpdateWindow, BITMAPINFO,
    BITMAPINFOHEADER, BI_RGB, CLEARTYPE_QUALITY, COLOR_3DFACE, DEFAULT_CHARSET, DIB_RGB_COLORS,
    DT_CALCRECT, DT_CENTER, DT_END_ELLIPSIS, DT_NOPREFIX, DT_SINGLELINE, DT_VCENTER,
    DT_WORDBREAK, FW_BOLD, FW_SEMIBOLD, HBITMAP, HBRUSH, HDC, HFONT, LOGPIXELSY, PAINTSTRUCT,
    PS_SOLID, RDW_ALLCHILDREN, RDW_ERASE, RDW_FRAME, RDW_INVALIDATE, RDW_UPDATENOW, SRCCOPY,
    TRANSPARENT,
};
use windows::Win32::Storage::FileSystem::{
    GetDiskFreeSpaceExW, MoveFileExW, SetFileAttributesW, FILE_ATTRIBUTE_NORMAL,
    MOVEFILE_DELAY_UNTIL_REBOOT,
};
use windows::Win32::System::Com::{
    CoCreateInstance, CoInitializeEx, CoTaskMemFree, CoUninitialize, IPersistFile,
    CLSCTX_INPROC_SERVER, COINIT_APARTMENTTHREADED,
};
use windows::Win32::System::Diagnostics::ToolHelp::{
    CreateToolhelp32Snapshot, Process32FirstW, Process32NextW, PROCESSENTRY32W, TH32CS_SNAPPROCESS,
};
use windows::Win32::System::LibraryLoader::{
    FindResourceW, GetModuleFileNameW, GetModuleHandleW, GetProcAddress, LoadLibraryExW,
    LoadResource, LockResource, SizeofResource, LOAD_LIBRARY_SEARCH_SYSTEM32,
};
use windows::Win32::System::Registry::{
    RegCloseKey, RegCreateKeyExW, RegDeleteKeyExW, RegGetValueW, RegSetValueExW, HKEY,
    HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE, KEY_WOW64_64KEY, KEY_WRITE, REG_DWORD,
    REG_OPTION_NON_VOLATILE, REG_SZ, RRF_RT_REG_DWORD, RRF_RT_REG_SZ, RRF_SUBKEY_WOW6464KEY,
};
use windows::Win32::System::Threading::{
    CreateProcessW, OpenProcess, WaitForSingleObject, CREATE_NO_WINDOW, PROCESS_INFORMATION,
    PROCESS_SYNCHRONIZE, PROCESS_TERMINATE, STARTUPINFOW,
};
use windows::Win32::UI::Accessibility::{HCF_HIGHCONTRASTON, HIGHCONTRASTW};
use windows::Win32::UI::Controls::{
    InitCommonControlsEx, SetWindowTheme, EM_SCROLL, EM_SETLIMITTEXT, EM_SETRECTNP, EM_SETSEL,
    ICC_STANDARD_CLASSES, INITCOMMONCONTROLSEX,
};
use windows::Win32::UI::Input::KeyboardAndMouse::{
    EnableWindow, GetFocus, IsWindowEnabled, ReleaseCapture, SetCapture, SetFocus, VK_DOWN,
    VK_LEFT, VK_NEXT, VK_PRIOR, VK_RIGHT, VK_SPACE, VK_TAB, VK_UP,
};
use windows::Win32::UI::Shell::{
    FOLDERID_CommonPrograms, FOLDERID_ProgramFiles, FOLDERID_PublicDesktop, IFileOpenDialog,
    IShellItem, IShellLinkW, SHChangeNotify, SHGetKnownFolderPath, ShellExecuteW, ShellLink,
    FOS_FORCEFILESYSTEM, FOS_PATHMUSTEXIST, FOS_PICKFOLDERS, KF_FLAG_DEFAULT, SHCNE_ASSOCCHANGED,
    SHCNF_IDLIST, SIGDN_FILESYSPATH,
};
use windows::Win32::UI::WindowsAndMessaging::{
    AdjustWindowRectEx, CreateWindowExW, DefWindowProcW, DestroyWindow, DispatchMessageW,
    GetClientRect, GetDlgCtrlID, GetMessageW, GetParent, GetSystemMetrics, GetWindowLongPtrW,
    GetWindowTextW, IsDialogMessageW, LoadCursorW, LoadImageW, MessageBoxW, PostMessageW,
    PostQuitMessage, RegisterClassExW, SendMessageW, KillTimer, SetTimer, SetWindowLongPtrW,
    SetWindowTextW, ShowWindow, SystemParametersInfoW, TranslateMessage, BM_GETCHECK,
    BM_SETCHECK, BN_CLICKED, BS_DEFPUSHBUTTON, BS_PUSHBUTTON, CS_HREDRAW, CS_VREDRAW,
    DLGC_BUTTON, DM_GETDEFID, EN_CHANGE, ES_AUTOHSCROLL, ES_AUTOVSCROLL, ES_MULTILINE,
    ES_READONLY, GWLP_USERDATA, HICON, HTCLIENT, IDC_ARROW, IDCANCEL, IDOK, IDYES, IMAGE_ICON,
    LBS_NOINTEGRALHEIGHT, LBS_NOSEL, LB_ADDSTRING, LB_SETTOPINDEX, LR_DEFAULTCOLOR,
    MB_DEFBUTTON2, MB_ICONERROR, MB_ICONINFORMATION, MB_ICONQUESTION, MB_ICONWARNING, MB_OK,
    MB_OKCANCEL, MB_YESNO, MSG, NONCLIENTMETRICSW, SB_PAGEDOWN, SB_PAGEUP, SM_CXICON, SM_CXSMICON,
    SM_CYICON, SM_CYSMICON, SPI_GETHIGHCONTRAST, SPI_GETNONCLIENTMETRICS, SPI_GETWORKAREA,
    SW_HIDE, SW_SHOW, SW_SHOWNORMAL, SYSTEM_PARAMETERS_INFO_UPDATE_FLAGS, WM_APP, WM_CLOSE,
    WM_COMMAND, WM_CREATE, WM_CTLCOLORBTN, WM_CTLCOLOREDIT, WM_CTLCOLORLISTBOX, WM_CTLCOLORSTATIC,
    WM_DESTROY, WM_ENABLE, WM_ERASEBKGND, WM_GETDLGCODE, WM_GETFONT, WM_KEYDOWN, WM_KEYUP,
    WM_KILLFOCUS, WM_LBUTTONDOWN, WM_LBUTTONUP, WM_PAINT, WM_SETFOCUS, WM_SETFONT, WM_SETICON,
    WM_SETTINGCHANGE, WM_SETTEXT, WM_SYSCOLORCHANGE, WM_THEMECHANGED, WM_TIMER, WM_USER,
    WNDCLASSEXW, WS_CAPTION, WS_CHILD, WS_CLIPCHILDREN, WS_EX_CLIENTEDGE, WS_EX_CONTROLPARENT,
    WS_MINIMIZEBOX, WS_OVERLAPPED, WS_SYSMENU, WS_TABSTOP, WS_VISIBLE, WS_VSCROLL,
};

const LOGO_PNG: &[u8] = include_bytes!("../../../assets/logo.png");
const LOGO_BG_PNG: &[u8] = include_bytes!("../../../assets/logo-bg.png");

const IDI_COM: u16 = 1;
const IDI_LOGO: u16 = 2;
const IDR_PAYLOAD: u16 = 101;

const ID_BACK: i32 = 100;
const ID_NEXT: i32 = 101;
const ID_CANCEL: i32 = IDCANCEL.0;
const ID_LICENSE: i32 = 110;
const ID_ACCEPT: i32 = 111;
const ID_PATH: i32 = 112;
const ID_BROWSE: i32 = 113;
const ID_STARTMENU: i32 = 114;
const ID_DESKTOP: i32 = 115;
const ID_DETAILS: i32 = 116;
const ID_LAUNCH: i32 = 117;
const ID_RETRY: i32 = 118;
const ID_UPDATE_TIMER: usize = 119;

const WM_INSTALL_STATUS: u32 = WM_APP + 1;
const WM_INSTALL_DONE: u32 = WM_APP + 2;
const WM_LICENSE_DONE: u32 = WM_APP + 3;

const K_WIDTH: i32 = 500;
const K_HEIGHT: i32 = 386;
const K_BAND: i32 = 339;
const K_HEADER: i32 = 58;
const K_WATERMARK: i32 = 164;

const WINDOW_CLASS: &str = "ComSetupWindow";
const CHECK_CLASS: &str = "ComSetupCheck";
const TITLE: &str = "Com Setup";

#[derive(Clone, Copy, PartialEq, Eq)]
enum Page {
    Welcome,
    License,
    Location,
    Options,
    Install,
    Finish,
}

#[derive(Clone, Copy)]
struct Theme {
    dark: bool,
    content: u32,
    panel: u32,
    text: u32,
    subtext: u32,
    line: u32,
    line_light: u32,
    field: u32,
    field_text: u32,
    accent: u32,
    track: u32,
    track_border: u32,
    box_border: u32,
    check: u32,
    content_brush: HBRUSH,
    panel_brush: HBRUSH,
    field_brush: HBRUSH,
}

impl Default for Theme {
    fn default() -> Self {
        Self {
            dark: false,
            content: 0,
            panel: 0,
            text: 0,
            subtext: 0,
            line: 0,
            line_light: 0,
            field: 0,
            field_text: 0,
            accent: colors::colorref(colors::PRIMARY),
            track: 0,
            track_border: 0,
            box_border: 0,
            check: 0x0f0f0f,
            content_brush: HBRUSH::default(),
            panel_brush: HBRUSH::default(),
            field_brush: HBRUSH::default(),
        }
    }
}

struct State {
    hwnd: HWND,
    dpi: i32,
    page: Page,
    theme: Theme,
    body_font: HFONT,
    bold_font: HFONT,
    title_font: HFONT,
    header_size: i32,
    header_bgra: Option<Vec<u8>>,
    watermark: HBITMAP,
    license_edit: HWND,
    accept_check: HWND,
    retry_button: HWND,
    path_edit: HWND,
    browse_button: HWND,
    start_menu_check: HWND,
    desktop_check: HWND,
    details_list: HWND,
    launch_check: HWND,
    back_button: HWND,
    next_button: HWND,
    cancel_button: HWND,
    install_dir: String,
    space_required: String,
    space_available: String,
    status: String,
    progress: i32,
    start_menu: bool,
    desktop: bool,
    update_mode: bool,
    update_pid: u32,
    installing: bool,
    installed: bool,
    failed: bool,
    keyboard_cues: bool,
    license_loading: bool,
    license_ready: bool,
    license_text: String,
    allow_dark_fn: Option<extern "system" fn(HWND, bool) -> bool>,
}

static STATE_PTR: AtomicPtr<State> = AtomicPtr::new(ptr::null_mut());

unsafe fn state_mut() -> Option<&'static mut State> {
    let p = STATE_PTR.load(Ordering::Relaxed);
    if p.is_null() { None } else { Some(&mut *p) }
}

unsafe fn state_ref() -> Option<&'static State> {
    let p = STATE_PTR.load(Ordering::Relaxed);
    if p.is_null() { None } else { Some(&*p) }
}

fn wide(s: &str) -> Vec<u16> {
    s.encode_utf16().chain(std::iter::once(0)).collect()
}

fn rgb(r: u8, g: u8, b: u8) -> u32 {
    (r as u32) | ((g as u32) << 8) | ((b as u32) << 16)
}

fn s(dpi: i32, v: i32) -> i32 {
    (v * dpi + 48) / 96
}

fn r(dpi: i32, x: i32, y: i32, w: i32, h: i32) -> RECT {
    RECT {
        left: s(dpi, x),
        top: s(dpi, y),
        right: s(dpi, x + w),
        bottom: s(dpi, y + h),
    }
}

fn blit_bgra_premul(dc: HDC, dst_x: i32, dst_y: i32, w: i32, h: i32, bgra: &[u8], bg_colorref: u32) {
    let uw = w.max(1) as usize;
    let uh = h.max(1) as usize;
    if bgra.len() < uw * uh * 4 {
        return;
    }
    let br = (bg_colorref & 0xff) as u32;
    let bg = ((bg_colorref >> 8) & 0xff) as u32;
    let bb = ((bg_colorref >> 16) & 0xff) as u32;
    let mut blended = vec![0u8; uw * uh * 4];
    for i in 0..(uw * uh) {
        let sb = bgra[i * 4] as u32;
        let sg = bgra[i * 4 + 1] as u32;
        let sr = bgra[i * 4 + 2] as u32;
        let sa = bgra[i * 4 + 3] as u32;
        let inv = 255 - sa;
        blended[i * 4] = (sb + (bb * inv + 127) / 255).min(255) as u8;
        blended[i * 4 + 1] = (sg + (bg * inv + 127) / 255).min(255) as u8;
        blended[i * 4 + 2] = (sr + (br * inv + 127) / 255).min(255) as u8;
        blended[i * 4 + 3] = 255;
    }
    let bi = BITMAPINFO {
        bmiHeader: BITMAPINFOHEADER {
            biSize: std::mem::size_of::<BITMAPINFOHEADER>() as u32,
            biWidth: w,
            biHeight: -h,
            biPlanes: 1,
            biBitCount: 32,
            biCompression: BI_RGB.0,
            ..Default::default()
        },
        ..Default::default()
    };
    let mut bits = ptr::null_mut();
    unsafe {
        let screen = GetDC(HWND::default());
        let bmp = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &mut bits, None, 0).unwrap_or_default();
        ReleaseDC(HWND::default(), screen);
        if bmp.0.is_null() || bits.is_null() {
            return;
        }
        ptr::copy_nonoverlapping(blended.as_ptr(), bits as *mut u8, blended.len());
        let mem = CreateCompatibleDC(dc);
        let old = SelectObject(mem, bmp);
        let _ = BitBlt(dc, dst_x, dst_y, w, h, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        let _ = DeleteDC(mem);
        let _ = DeleteObject(bmp);
    }
}

fn self_path() -> String {
    let mut buf = vec![0u16; 260];
    loop {
        let n = unsafe { GetModuleFileNameW(None, &mut buf) } as usize;
        if n < buf.len() {
            buf.truncate(n);
            return String::from_utf16_lossy(&buf);
        }
        buf.resize(buf.len() * 2, 0);
    }
}

fn known_folder(id: &windows::core::GUID) -> String {
    unsafe {
        if let Ok(raw) = SHGetKnownFolderPath(id, KF_FLAG_DEFAULT, None) {
            let s = raw.to_string().unwrap_or_default();
            CoTaskMemFree(Some(raw.0 as *const _));
            s
        } else {
            String::new()
        }
    }
}

fn reg_read_sz(root: HKEY, subkey: &str, value: &str) -> String {
    let sk = wide(subkey);
    let vn = wide(value);
    let mut buf = vec![0u16; 520];
    let mut size = (buf.len() * 2) as u32;
    let res = unsafe {
        RegGetValueW(
            root,
            PCWSTR(sk.as_ptr()),
            PCWSTR(vn.as_ptr()),
            RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY,
            None,
            Some(buf.as_mut_ptr() as *mut _),
            Some(&mut size),
        )
    };
    if res.is_ok() {
        let chars = (size as usize / 2).saturating_sub(1);
        String::from_utf16_lossy(&buf[..chars])
    } else {
        String::new()
    }
}

fn reg_write_sz(key: HKEY, name: &str, val: &str) {
    let n = wide(name);
    let v = wide(val);
    let bytes = unsafe { std::slice::from_raw_parts(v.as_ptr() as *const u8, v.len() * 2) };
    let _ = unsafe { RegSetValueExW(key, PCWSTR(n.as_ptr()), 0, REG_SZ, Some(bytes)) };
}

fn reg_write_dword(key: HKEY, name: &str, val: u32) {
    let n = wide(name);
    let bytes = val.to_le_bytes();
    let _ = unsafe { RegSetValueExW(key, PCWSTR(n.as_ptr()), 0, REG_DWORD, Some(&bytes)) };
}

fn load_payload() -> Option<&'static [u8]> {
    unsafe {
        let hinst = GetModuleHandleW(None).ok()?;
        let res = FindResourceW(hinst, PCWSTR(IDR_PAYLOAD as *const u16), PCWSTR(10 as *const u16));
        if res.0.is_null() {
            return None;
        }
        let mem = LoadResource(hinst, res).ok()?;
        let ptr = LockResource(mem) as *const u8;
        let len = SizeofResource(hinst, res) as usize;
        if ptr.is_null() || len == 0 {
            return None;
        }
        Some(std::slice::from_raw_parts(ptr, len))
    }
}

fn system_uses_dark_mode() -> bool {
    let sk = wide("Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize");
    let vn = wide("AppsUseLightTheme");
    let mut val: u32 = 1;
    let mut size: u32 = 4;
    let res = unsafe {
        RegGetValueW(
            HKEY_CURRENT_USER,
            PCWSTR(sk.as_ptr()),
            PCWSTR(vn.as_ptr()),
            RRF_RT_REG_DWORD,
            None,
            Some(&mut val as *mut _ as *mut _),
            Some(&mut size),
        )
    };
    if res.is_err() {
        return false;
    }
    let mut hc = HIGHCONTRASTW {
        cbSize: std::mem::size_of::<HIGHCONTRASTW>() as u32,
        dwFlags: Default::default(),
        lpszDefaultScheme: PWSTR::null(),
    };
    if unsafe {
        SystemParametersInfoW(
            SPI_GETHIGHCONTRAST,
            hc.cbSize,
            Some(&mut hc as *mut _ as *mut _),
            SYSTEM_PARAMETERS_INFO_UPDATE_FLAGS(0),
        )
    }
    .is_ok()
        && (hc.dwFlags.0 & HCF_HIGHCONTRASTON.0) != 0
    {
        return false;
    }
    val == 0
}

fn init_dark_mode() -> Option<extern "system" fn(HWND, bool) -> bool> {
    let lib = wide("uxtheme.dll");
    let ux = unsafe { LoadLibraryExW(PCWSTR(lib.as_ptr()), None, LOAD_LIBRARY_SEARCH_SYSTEM32) }.ok()?;
    unsafe {
        if let Some(p) = GetProcAddress(ux, PCSTR(135 as *const u8)) {
            let set_mode: extern "system" fn(i32) -> i32 = std::mem::transmute(p);
            set_mode(1);
        }
        if let Some(p) = GetProcAddress(ux, PCSTR(104 as *const u8)) {
            let refresh: extern "system" fn() = std::mem::transmute(p);
            refresh();
        }
        GetProcAddress(ux, PCSTR(133 as *const u8)).map(|p| std::mem::transmute(p))
    }
}

fn theme_control(hwnd: HWND, dark: bool, dark_theme: &str, allow_dark: Option<extern "system" fn(HWND, bool) -> bool>) {
    if hwnd.0.is_null() {
        return;
    }
    if let Some(f) = allow_dark {
        f(hwnd, dark);
    }
    let name = wide(if dark { dark_theme } else { "Explorer" });
    let _ = unsafe { SetWindowTheme(hwnd, PCWSTR(name.as_ptr()), None) };
    let _ = unsafe { SendMessageW(hwnd, WM_THEMECHANGED, WPARAM(0), LPARAM(0)) };
}

fn apply_theme(st: &mut State) {
    let dark = system_uses_dark_mode();
    st.theme.dark = dark;
    if dark {
        st.theme.content = rgb(32, 32, 32);
        st.theme.panel = rgb(43, 43, 43);
        st.theme.text = rgb(255, 255, 255);
        st.theme.subtext = rgb(206, 206, 206);
        st.theme.line = rgb(64, 64, 64);
        st.theme.line_light = rgb(64, 64, 64);
        st.theme.field = rgb(25, 25, 25);
        st.theme.field_text = rgb(240, 240, 240);
        st.theme.track = rgb(55, 55, 55);
        st.theme.track_border = rgb(80, 80, 80);
        st.theme.box_border = rgb(170, 170, 170);
    } else {
        st.theme.content = unsafe { GetSysColor(COLOR_3DFACE) };
        st.theme.panel = rgb(255, 255, 255);
        st.theme.text = rgb(0, 0, 0);
        st.theme.subtext = rgb(0, 0, 0);
        st.theme.line = rgb(160, 160, 160);
        st.theme.line_light = rgb(255, 255, 255);
        st.theme.field = rgb(255, 255, 255);
        st.theme.field_text = rgb(0, 0, 0);
        st.theme.track = rgb(230, 230, 230);
        st.theme.track_border = rgb(188, 188, 188);
        st.theme.box_border = rgb(51, 51, 51);
    }
    st.theme.accent = colors::colorref(colors::PRIMARY);
    st.theme.check = rgb(15, 15, 15);

    unsafe {
        if !st.theme.content_brush.0.is_null() {
            let _ = DeleteObject(st.theme.content_brush);
        }
        if !st.theme.panel_brush.0.is_null() {
            let _ = DeleteObject(st.theme.panel_brush);
        }
        if !st.theme.field_brush.0.is_null() {
            let _ = DeleteObject(st.theme.field_brush);
        }
        st.theme.content_brush = CreateSolidBrush(windows::Win32::Foundation::COLORREF(st.theme.content));
        st.theme.panel_brush = CreateSolidBrush(windows::Win32::Foundation::COLORREF(st.theme.panel));
        st.theme.field_brush = CreateSolidBrush(windows::Win32::Foundation::COLORREF(st.theme.field));
    }

    if !st.hwnd.0.is_null() {
        if let Some(f) = st.allow_dark_fn {
            f(st.hwnd, dark);
        }
        let d: i32 = if dark { 1 } else { 0 };
        unsafe {
            if DwmSetWindowAttribute(
                st.hwnd,
                windows::Win32::Graphics::Dwm::DWMWINDOWATTRIBUTE(20),
                &d as *const _ as *const _,
                4,
            )
            .is_err()
            {
                let _ = DwmSetWindowAttribute(
                    st.hwnd,
                    windows::Win32::Graphics::Dwm::DWMWINDOWATTRIBUTE(19),
                    &d as *const _ as *const _,
                    4,
                );
            }
        }
        theme_control(st.license_edit, dark, "DarkMode_Explorer", st.allow_dark_fn);
        theme_control(st.path_edit, dark, "DarkMode_CFD", st.allow_dark_fn);
        theme_control(st.details_list, dark, "DarkMode_Explorer", st.allow_dark_fn);
        theme_control(st.browse_button, dark, "DarkMode_Explorer", st.allow_dark_fn);
        theme_control(st.retry_button, dark, "DarkMode_Explorer", st.allow_dark_fn);
        theme_control(st.back_button, dark, "DarkMode_Explorer", st.allow_dark_fn);
        theme_control(st.next_button, dark, "DarkMode_Explorer", st.allow_dark_fn);
        theme_control(st.cancel_button, dark, "DarkMode_Explorer", st.allow_dark_fn);
        unsafe {
            let _ = RedrawWindow(st.hwnd, None, None, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN | RDW_UPDATENOW);
        }
    }
}

fn fill(dc: HDC, rc: RECT, color: u32) {
    unsafe {
        let brush = CreateSolidBrush(windows::Win32::Foundation::COLORREF(color));
        let _ = FillRect(dc, &rc, brush);
        let _ = DeleteObject(brush);
    }
}

fn hline(dc: HDC, x0: i32, x1: i32, y: i32, color: u32) {
    fill(dc, RECT { left: x0, top: y, right: x1, bottom: y + 1 }, color);
}

fn frame(dc: HDC, rc: RECT, color: u32) {
    hline(dc, rc.left, rc.right, rc.top, color);
    hline(dc, rc.left, rc.right, rc.bottom - 1, color);
    fill(dc, RECT { left: rc.left, top: rc.top, right: rc.left + 1, bottom: rc.bottom }, color);
    fill(dc, RECT { left: rc.right - 1, top: rc.top, right: rc.right, bottom: rc.bottom }, color);
}

fn draw_text(dc: HDC, font: HFONT, color: u32, mut rc: RECT, s: &str, flags: u32) {
    let mut w = wide(s);
    let len = w.len() - 1;
    unsafe {
        let old = SelectObject(dc, font);
        SetTextColor(dc, windows::Win32::Foundation::COLORREF(color));
        SetBkMode(dc, TRANSPARENT);
        DrawTextW(
            dc,
            &mut w[..len],
            &mut rc,
            windows::Win32::Graphics::Gdi::DRAW_TEXT_FORMAT(flags | DT_NOPREFIX.0),
        );
        SelectObject(dc, old);
    }
}

fn make_watermark(w: i32, h: i32) -> HBITMAP {
    let bi = BITMAPINFO {
        bmiHeader: BITMAPINFOHEADER {
            biSize: std::mem::size_of::<BITMAPINFOHEADER>() as u32,
            biWidth: w,
            biHeight: -h,
            biPlanes: 1,
            biBitCount: 32,
            biCompression: BI_RGB.0,
            ..Default::default()
        },
        ..Default::default()
    };
    let mut bits = ptr::null_mut();
    unsafe {
        let screen = GetDC(HWND::default());
        let bmp = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &mut bits, None, 0).unwrap_or_default();
        ReleaseDC(HWND::default(), screen);
        if bmp.0.is_null() {
            return bmp;
        }
        let dc = CreateCompatibleDC(HDC::default());
        let old = SelectObject(dc, bmp);
        for y in 0..h {
            let t = y as f32 / h as f32;
            let cr = (14.0 + 18.0 * t) as u8;
            let cg = (18.0 + 28.0 * t) as u8;
            let cb = (26.0 + 52.0 * t) as u8;
            fill(dc, RECT { left: 0, top: y, right: w, bottom: y + 1 }, rgb(cr, cg, cb));
        }

        let icon_size = w * 2 / 3;
        let icon_x = (w - icon_size) / 2;
        let icon_y = h / 2 - icon_size;
        if let Some(bgra) = image_scale::decode_png_bgra_sized(LOGO_PNG, icon_size as u32, icon_size as u32) {
            if !bits.is_null() {
                let dst = std::slice::from_raw_parts_mut(bits as *mut u8, (w * h * 4) as usize);
                let isz = icon_size as usize;
                for sy in 0..isz {
                    let dy = icon_y + sy as i32;
                    if dy < 0 || dy >= h {
                        continue;
                    }
                    for sx in 0..isz {
                        let dx = icon_x + sx as i32;
                        if dx < 0 || dx >= w {
                            continue;
                        }
                        let si = (sy * isz + sx) * 4;
                        let di = ((dy * w + dx) * 4) as usize;
                        let sb = bgra[si] as u32;
                        let sg = bgra[si + 1] as u32;
                        let sr = bgra[si + 2] as u32;
                        let sa = bgra[si + 3] as u32;
                        let inv = 255 - sa;
                        dst[di] = (sb + (dst[di] as u32 * inv + 127) / 255).min(255) as u8;
                        dst[di + 1] = (sg + (dst[di + 1] as u32 * inv + 127) / 255).min(255) as u8;
                        dst[di + 2] = (sr + (dst[di + 2] as u32 * inv + 127) / 255).min(255) as u8;
                        dst[di + 3] = 255;
                    }
                }
            }
        }

        let height = -(h * 9 / 100);
        let fam = wide("Segoe UI");
        let f1 = CreateFontW(height, 0, 0, 0, FW_BOLD.0 as i32, 0, 0, 0, DEFAULT_CHARSET.0 as u32, 0, 0, CLEARTYPE_QUALITY.0 as u32, 0, PCWSTR(fam.as_ptr()));
        draw_text(
            dc,
            f1,
            rgb(232, 236, 244),
            RECT { left: 0, top: h / 2 + h / 40, right: w, bottom: h / 2 + h / 6 },
            version::APP_NAME,
            DT_CENTER.0 | DT_SINGLELINE.0 | DT_VCENTER.0,
        );
        let _ = DeleteObject(f1);

        let f2 = CreateFontW(height / 2, 0, 0, 0, FW_SEMIBOLD.0 as i32, 0, 0, 0, DEFAULT_CHARSET.0 as u32, 0, 0, CLEARTYPE_QUALITY.0 as u32, 0, PCWSTR(fam.as_ptr()));
        draw_text(
            dc,
            f2,
            colors::colorref(colors::HIGHLIGHT),
            RECT { left: 0, top: h / 2 + h / 6, right: w, bottom: h / 2 + h / 6 + h / 14 },
            version::APP_VERSION,
            DT_CENTER.0 | DT_SINGLELINE.0 | DT_VCENTER.0,
        );
        let _ = DeleteObject(f2);
        SelectObject(dc, old);
        let _ = DeleteDC(dc);
        bmp
    }
}

fn format_bytes(bytes: u64) -> String {
    if bytes >= 1024 * 1024 * 1024 {
        format!("{:.2} GB", bytes as f64 / (1024.0 * 1024.0 * 1024.0))
    } else if bytes >= 1024 * 1024 {
        format!("{:.1} MB", bytes as f64 / (1024.0 * 1024.0))
    } else {
        format!("{} KB", bytes / 1024)
    }
}

fn default_dir() -> String {
    let existing = reg_read_sz(HKEY_LOCAL_MACHINE, version::APP_REG_KEY, "InstallPath");
    if !existing.is_empty() {
        return existing;
    }
    format!("{}\\{}", known_folder(&FOLDERID_ProgramFiles), version::INSTALL_DIR_NAME)
}

fn known_folder_fallback(id: &windows::core::GUID, env_var: &str, suffix: &str) -> String {
    let kf = known_folder(id);
    if !kf.is_empty() && Path::new(&kf).exists() {
        return kf;
    }
    if let Ok(base) = env::var(env_var) {
        let p = format!("{}{}", base, suffix);
        if !p.is_empty() {
            return p;
        }
    }
    kf
}

fn start_menu_shortcut() -> String {
    let dir = known_folder_fallback(&FOLDERID_CommonPrograms, "ProgramData", "\\Microsoft\\Windows\\Start Menu\\Programs");
    format!("{}\\Com.lnk", dir.trim_end_matches('\\'))
}

fn desktop_shortcut() -> String {
    let dir = known_folder_fallback(&FOLDERID_PublicDesktop, "PUBLIC", "\\Desktop");
    format!("{}\\Com.lnk", dir.trim_end_matches('\\'))
}

fn normalize_crlf_utf8(s: &str) -> String {
    s.replace("\r\n", "\n").replace('\n', "\r\n")
}

fn com_processes() -> Vec<u32> {
    let mut out = Vec::new();
    unsafe {
        let Ok(snap) = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0) else {
            return out;
        };
        let mut pe = PROCESSENTRY32W {
            dwSize: std::mem::size_of::<PROCESSENTRY32W>() as u32,
            ..Default::default()
        };
        if Process32FirstW(snap, &mut pe).is_ok() {
            loop {
                let len = pe.szExeFile.iter().position(|&c| c == 0).unwrap_or(pe.szExeFile.len());
                let name = String::from_utf16_lossy(&pe.szExeFile[..len]);
                if name.eq_ignore_ascii_case(version::EXE_NAME) {
                    out.push(pe.th32ProcessID);
                }
                if Process32NextW(snap, &mut pe).is_err() {
                    break;
                }
            }
        }
        let _ = CloseHandle(snap);
    }
    out
}

fn msgbox(owner: HWND, text: &str, caption: &str, flags: u32) -> i32 {
    let t = wide(text);
    let c = wide(caption);
    unsafe {
        MessageBoxW(
            owner,
            PCWSTR(t.as_ptr()),
            PCWSTR(c.as_ptr()),
            windows::Win32::UI::WindowsAndMessaging::MESSAGEBOX_STYLE(flags),
        )
        .0
    }
}

fn close_com(owner: HWND, update_mode: bool, update_pid: u32) -> bool {
    if update_mode && update_pid != 0 {
        unsafe {
            if let Ok(h) = OpenProcess(PROCESS_SYNCHRONIZE, false, update_pid) {
                WaitForSingleObject(h, 15000);
                let _ = CloseHandle(h);
            }
        }
    }
    let mut attempt = 0;
    loop {
        let pids = com_processes();
        if pids.is_empty() {
            return true;
        }
        if update_mode {
            if attempt >= 3 {
                return false;
            }
        } else if msgbox(
            owner,
            "Com is currently running.\n\nClick OK to close Com and continue, or Cancel to stop.",
            TITLE,
            MB_OKCANCEL.0 | MB_ICONWARNING.0,
        ) != IDOK.0
        {
            return false;
        }
        for pid in pids {
            unsafe {
                if let Ok(h) = OpenProcess(PROCESS_TERMINATE | PROCESS_SYNCHRONIZE, false, pid) {
                    let _ = windows::Win32::System::Threading::TerminateProcess(h, 0);
                    WaitForSingleObject(h, 5000);
                    let _ = CloseHandle(h);
                }
            }
        }
        attempt += 1;
    }
}

fn create_shortcut(lnk: &str, target: &str, dir: &str) -> Result<(), String> {
    if let Some(parent) = Path::new(lnk).parent() {
        let _ = fs::create_dir_all(parent);
    }
    unsafe {
        let link: IShellLinkW = CoCreateInstance(&ShellLink, None, CLSCTX_INPROC_SERVER)
            .map_err(|e| format!("CoCreateInstance ShellLink failed: {}", e))?;
        let t = wide(target);
        let d = wide(dir);
        let desc = wide(version::APP_NAME);
        link.SetPath(PCWSTR(t.as_ptr())).map_err(|e| format!("SetPath failed: {}", e))?;
        link.SetWorkingDirectory(PCWSTR(d.as_ptr())).map_err(|e| format!("SetWorkingDirectory failed: {}", e))?;
        link.SetIconLocation(PCWSTR(t.as_ptr()), -2).map_err(|e| format!("SetIconLocation failed: {}", e))?;
        link.SetDescription(PCWSTR(desc.as_ptr())).map_err(|e| format!("SetDescription failed: {}", e))?;
        let file: IPersistFile = link.cast().map_err(|e| format!("Query IPersistFile failed: {}", e))?;
        let l = wide(lnk);
        file.Save(PCWSTR(l.as_ptr()), true).map_err(|e| format!("Save {} failed: {}", lnk, e))?;
    }
    if Path::new(lnk).exists() {
        Ok(())
    } else {
        Err(format!("Shortcut file not found after save: {}", lnk))
    }
}

fn launch_com(dir: &str) {
    let exe = format!("{}\\{}", dir, version::EXE_NAME);
    let op = wide("open");
    let e = wide(&exe);
    let d = wide(dir);
    unsafe {
        ShellExecuteW(HWND::default(), PCWSTR(op.as_ptr()), PCWSTR(e.as_ptr()), None, PCWSTR(d.as_ptr()), SW_SHOWNORMAL);
    }
}

fn delete_file_retry(path: &Path) {
    for _ in 0..20 {
        let w = wide(&path.display().to_string());
        unsafe { let _ = SetFileAttributesW(PCWSTR(w.as_ptr()), FILE_ATTRIBUTE_NORMAL); }
        if fs::remove_file(path).is_ok() || !path.exists() {
            return;
        }
        thread::sleep(std::time::Duration::from_millis(150));
    }
}

fn delete_self_soon(path: &str) {
    let cmd_exe = format!("{}\\System32\\cmd.exe", env::var("SystemRoot").unwrap_or_else(|_| "C:\\Windows".to_string()));
    let cmd = format!("\"{}\" /c ping 127.0.0.1 -n 3 >nul & del /f /q \"{}\"", cmd_exe, path);
    let mut cmd_w = wide(&cmd);
    let exe_w = wide(&cmd_exe);
    let si = STARTUPINFOW {
        cb: std::mem::size_of::<STARTUPINFOW>() as u32,
        ..Default::default()
    };
    let mut pi = PROCESS_INFORMATION::default();
    unsafe {
        if CreateProcessW(
            PCWSTR(exe_w.as_ptr()),
            PWSTR(cmd_w.as_mut_ptr()),
            None,
            None,
            false,
            CREATE_NO_WINDOW,
            None,
            None,
            &si,
            &mut pi,
        )
        .is_ok()
        {
            let _ = CloseHandle(pi.hThread);
            let _ = CloseHandle(pi.hProcess);
        }
        let p = wide(path);
        let _ = MoveFileExW(PCWSTR(p.as_ptr()), PCWSTR::null(), MOVEFILE_DELAY_UNTIL_REBOOT);
    }
}

fn spawn_license_fetch(hwnd: HWND) {
    let hwnd_val = hwnd.0 as isize;
    thread::spawn(move || {
        let res = http::fetch_https_text("raw.githubusercontent.com", "/elistrrdev/Com/main/LICENSE");
        let raw = Box::into_raw(Box::new(res));
        unsafe {
            let _ = PostMessageW(HWND(hwnd_val as *mut _), WM_LICENSE_DONE, WPARAM(0), LPARAM(raw as isize));
        }
    });
}

fn post_status(hwnd: HWND, text: String, percent: i32) {
    let raw = Box::into_raw(Box::new(text));
    unsafe {
        let _ = PostMessageW(hwnd, WM_INSTALL_STATUS, WPARAM(percent as usize), LPARAM(raw as isize));
    }
}

fn post_done(hwnd: HWND, ok: bool, err: String) {
    let raw = Box::into_raw(Box::new(err));
    unsafe {
        let _ = PostMessageW(hwnd, WM_INSTALL_DONE, WPARAM(if ok { 1 } else { 0 }), LPARAM(raw as isize));
    }
}

fn spawn_install(hwnd: HWND, dir: String, start_menu: bool, desktop: bool, update_mode: bool, update_pid: u32, license_text: String) {
    let hwnd_val = hwnd.0 as isize;
    thread::spawn(move || {
        let hwnd = HWND(hwnd_val as *mut _);
        unsafe { let _ = CoInitializeEx(None, COINIT_APARTMENTTHREADED); }

        post_status(hwnd, if update_mode { "Waiting for Com to close..." } else { "Checking for a running Com..." }.to_string(), 5);
        if !close_com(hwnd, update_mode, update_pid) {
            post_done(hwnd, false, "Setup was cancelled because Com is still running.".to_string());
            unsafe { CoUninitialize() };
            return;
        }

        let mut lic = license_text;
        if lic.is_empty() {
            post_status(hwnd, "Fetching latest LICENSE from GitHub...".to_string(), 10);
            match http::fetch_https_text("raw.githubusercontent.com", "/elistrrdev/Com/main/LICENSE") {
                Ok(text) => lic = text,
                Err(e) => {
                    post_done(hwnd, false, format!("Could not fetch LICENSE from GitHub:\n{}", e));
                    unsafe { CoUninitialize() };
                    return;
                }
            }
        }

        post_status(hwnd, format!("Create folder: {}", dir), 18);
        if fs::create_dir_all(&dir).is_err() {
            post_done(hwnd, false, format!("Could not create the folder:\n{}", dir));
            unsafe { CoUninitialize() };
            return;
        }

        let Some(raw_payload) = load_payload() else {
            post_done(hwnd, false, "Embedded payload could not be loaded.".to_string());
            unsafe { CoUninitialize() };
            return;
        };
        let Some(exe_bytes) = payload::unpack(raw_payload) else {
            post_done(hwnd, false, "Embedded payload could not be unpacked.".to_string());
            unsafe { CoUninitialize() };
            return;
        };

        let exe_path = format!("{}\\{}", dir, version::EXE_NAME);
        post_status(hwnd, format!("Extract: {}", version::EXE_NAME), 38);
        let mut wrote = false;
        for _ in 0..20 {
            if fs::write(&exe_path, &exe_bytes).is_ok() {
                wrote = true;
                break;
            }
            thread::sleep(std::time::Duration::from_millis(150));
        }
        if !wrote {
            post_done(hwnd, false, format!("Could not write:\n{}", exe_path));
            unsafe { CoUninitialize() };
            return;
        }

        let uninst_path = format!("{}\\{}", dir, version::UNINSTALL_EXE_NAME);
        post_status(hwnd, "Create uninstaller: uninstall.exe".to_string(), 60);
        if fs::copy(self_path(), &uninst_path).is_err() {
            post_done(hwnd, false, format!("Could not write:\n{}", uninst_path));
            unsafe { CoUninitialize() };
            return;
        }

        let lic_path = format!("{}\\LICENSE.txt", dir);
        post_status(hwnd, "Save latest LICENSE.txt".to_string(), 70);
        if fs::write(&lic_path, lic.as_bytes()).is_err() {
            post_done(hwnd, false, format!("Could not write:\n{}", lic_path));
            unsafe { CoUninitialize() };
            return;
        }

        let sm = start_menu_shortcut();
        let dk = desktop_shortcut();
        if start_menu {
            post_status(hwnd, format!("Create Start Menu shortcut: {}", sm), 80);
            if let Err(e) = create_shortcut(&sm, &exe_path, &dir) {
                post_status(hwnd, format!("Warning: {}", e), 82);
            }
        } else {
            let _ = fs::remove_file(&sm);
        }
        if desktop {
            post_status(hwnd, format!("Create Desktop shortcut: {}", dk), 85);
            if let Err(e) = create_shortcut(&dk, &exe_path, &dir) {
                post_status(hwnd, format!("Warning: {}", e), 87);
            }
        } else {
            let _ = fs::remove_file(&dk);
        }

        post_status(hwnd, "Register Com in Apps and Features".to_string(), 92);
        unsafe {
            let mut key = HKEY::default();
            let uk = wide(version::UNINSTALL_REG_KEY);
            if RegCreateKeyExW(HKEY_LOCAL_MACHINE, PCWSTR(uk.as_ptr()), 0, None, REG_OPTION_NON_VOLATILE, KEY_WRITE | KEY_WOW64_64KEY, None, &mut key, None).is_ok() {
                reg_write_sz(key, "DisplayName", version::APP_NAME);
                reg_write_sz(key, "DisplayVersion", version::APP_VERSION);
                reg_write_sz(key, "Publisher", version::PUBLISHER);
                reg_write_sz(key, "DisplayIcon", &format!("{},0", exe_path));
                reg_write_sz(key, "InstallLocation", &dir);
                reg_write_sz(key, "UninstallString", &format!("\"{}\"", uninst_path));
                reg_write_sz(key, "QuietUninstallString", &format!("\"{}\"", uninst_path));
                reg_write_sz(key, "URLInfoAbout", version::REPO_URL);
                reg_write_sz(key, "HelpLink", version::REPO_URL);
                reg_write_dword(key, "EstimatedSize", ((exe_bytes.len() * 2) / 1024) as u32);
                reg_write_dword(key, "NoModify", 1);
                reg_write_dword(key, "NoRepair", 1);
                let _ = RegCloseKey(key);
            }
            let ak = wide(version::APP_REG_KEY);
            if RegCreateKeyExW(HKEY_LOCAL_MACHINE, PCWSTR(ak.as_ptr()), 0, None, REG_OPTION_NON_VOLATILE, KEY_WRITE | KEY_WOW64_64KEY, None, &mut key, None).is_ok() {
                reg_write_sz(key, "InstallPath", &dir);
                reg_write_sz(key, "Version", version::APP_VERSION);
                let _ = RegCloseKey(key);
            }
            SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, None, None);
        }

        post_status(hwnd, "Completed".to_string(), 100);
        post_done(hwnd, true, String::new());
        unsafe { CoUninitialize() };
    });
}

fn is_checked(hwnd: HWND) -> bool {
    unsafe { SendMessageW(hwnd, BM_GETCHECK, WPARAM(0), LPARAM(0)).0 == 1 }
}

fn show_page(st: &mut State, page: Page) {
    st.page = page;
    let vis = |h: HWND, b: bool| unsafe {
        let _ = ShowWindow(h, if b { SW_SHOW } else { SW_HIDE });
    };
    vis(st.license_edit, page == Page::License);
    vis(st.accept_check, page == Page::License);
    vis(st.retry_button, page == Page::License && !st.license_loading && !st.license_ready);
    vis(st.path_edit, page == Page::Location);
    vis(st.browse_button, page == Page::Location);
    vis(st.start_menu_check, page == Page::Options);
    vis(st.desktop_check, page == Page::Options);
    vis(st.details_list, page == Page::Install);
    vis(st.launch_check, page == Page::Finish);

    unsafe {
        let _ = EnableWindow(st.back_button, page == Page::License || page == Page::Location || page == Page::Options);
        let _ = EnableWindow(st.accept_check, st.license_ready);
        let next_enabled = match page {
            Page::Install => false,
            Page::License => st.license_ready && is_checked(st.accept_check),
            _ => true,
        };
        let _ = EnableWindow(st.next_button, next_enabled);
        let _ = EnableWindow(st.cancel_button, page != Page::Install && page != Page::Finish);
        let next_lbl = wide(match page {
            Page::Options => "&Install",
            Page::Finish => "&Finish",
            _ => "&Next >",
        });
        let _ = SetWindowTextW(st.next_button, PCWSTR(next_lbl.as_ptr()));
        let cancel_lbl = wide("Cancel");
        let _ = SetWindowTextW(st.cancel_button, PCWSTR(cancel_lbl.as_ptr()));
        let _ = RedrawWindow(st.hwnd, None, None, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
    }
}

fn update_space(st: &mut State) {
    let req = load_payload().map(payload::unpacked_size).unwrap_or(0) as u64 * 2;
    st.space_required = format!("Space required: {}", format_bytes(req));
    let mut buf = [0u16; 520];
    let n = unsafe { GetWindowTextW(st.path_edit, &mut buf) } as usize;
    let mut probe = PathBuf::from(String::from_utf16_lossy(&buf[..n]));
    let mut avail = None;
    loop {
        let p = wide(&probe.display().to_string());
        let mut free: u64 = 0;
        if unsafe { GetDiskFreeSpaceExW(PCWSTR(p.as_ptr()), None, None, Some(&mut free)) }.is_ok() {
            avail = Some(free);
            break;
        }
        if !probe.pop() {
            break;
        }
    }
    st.space_available = match avail {
        Some(v) => format!("Space available: {}", format_bytes(v)),
        None => "Space available: unknown".to_string(),
    };
    let rc = r(st.dpi, 36, 210, 428, 44);
    unsafe { let _ = InvalidateRect(st.hwnd, Some(&rc), false); }
}

fn paint(st: &State, dc: HDC) {
    let mut client = RECT::default();
    unsafe { let _ = GetClientRect(st.hwnd, &mut client); }
    let dpi = st.dpi;
    fill(dc, client, st.theme.content);

    if st.page == Page::Welcome || st.page == Page::Finish {
        fill(dc, RECT { left: 0, top: 0, right: client.right, bottom: s(dpi, K_BAND) }, st.theme.panel);
        if !st.watermark.0.is_null() {
            unsafe {
                let mem = CreateCompatibleDC(dc);
                let old = SelectObject(mem, st.watermark);
                let _ = BitBlt(dc, 0, 0, s(dpi, K_WATERMARK), s(dpi, K_BAND), mem, 0, 0, SRCCOPY);
                SelectObject(mem, old);
                let _ = DeleteDC(mem);
            }
        }
        if st.page == Page::Welcome {
            draw_text(
                dc,
                st.title_font,
                st.theme.text,
                r(dpi, 176, 16, 312, 50),
                &format!("Welcome to Com {} Setup", version::APP_VERSION),
                DT_WORDBREAK.0,
            );
            draw_text(
                dc,
                st.body_font,
                st.theme.text,
                r(dpi, 176, 70, 312, 250),
                &format!(
                    "This wizard will guide you through the installation of Com {}.\r\n\r\n\
                     Com is a Minecraft Java Edition 1.7.10 and 1.8.9 launcher that keeps everything organized in %APPDATA%\\Com-Client.\r\n\r\n\
                     Setup requires an internet connection to fetch the latest license from GitHub.\r\n\r\n\
                     Click Next to continue.",
                    version::APP_VERSION
                ),
                DT_WORDBREAK.0,
            );
        } else {
            draw_text(
                dc,
                st.title_font,
                st.theme.text,
                r(dpi, 176, 16, 312, 50),
                &format!("Completing Com {} Setup", version::APP_VERSION),
                DT_WORDBREAK.0,
            );
            draw_text(
                dc,
                st.body_font,
                st.theme.text,
                r(dpi, 176, 70, 312, 120),
                &format!("Com {} has been installed on your computer.\r\n\r\nClick Finish to close Setup.", version::APP_VERSION),
                DT_WORDBREAK.0,
            );
        }
    } else {
        fill(dc, RECT { left: 0, top: 0, right: client.right, bottom: s(dpi, K_HEADER) }, st.theme.panel);
        hline(dc, 0, client.right, s(dpi, K_HEADER), st.theme.line);
        hline(dc, 0, client.right, s(dpi, K_HEADER) + 1, st.theme.line_light);

        let (title, sub) = match st.page {
            Page::License => ("License Agreement", format!("Latest license from GitHub for Com {}.", version::APP_VERSION)),
            Page::Location => ("Choose Install Location", format!("Choose the folder in which to install Com {}.", version::APP_VERSION)),
            Page::Options => ("Choose Additional Tasks", "Which additional tasks should be performed?".to_string()),
            Page::Install if st.update_mode => ("Updating", format!("Please wait while Com is updated to {}.", version::APP_VERSION)),
            Page::Install => ("Installing", format!("Please wait while Com {} is being installed.", version::APP_VERSION)),
            _ => ("", String::new()),
        };
        draw_text(dc, st.bold_font, st.theme.text, r(dpi, 20, 11, 400, 18), title, DT_SINGLELINE.0);
        draw_text(dc, st.body_font, st.theme.subtext, r(dpi, 34, 30, 390, 18), &sub, DT_SINGLELINE.0 | DT_END_ELLIPSIS.0);
        if let Some(bgra) = &st.header_bgra {
            blit_bgra_premul(dc, s(dpi, K_WIDTH - 49 - 8), s(dpi, 4), st.header_size, st.header_size, bgra, st.theme.panel);
        }

        match st.page {
            Page::License => {
                let hint = if st.license_loading {
                    "Fetching latest license from GitHub..."
                } else if !st.license_ready {
                    "Could not load the license. Check your internet connection and click Retry."
                } else {
                    "Press Page Down to see the rest of the agreement."
                };
                draw_text(dc, st.body_font, st.theme.text, r(dpi, 36, 70, 428, 18), hint, DT_SINGLELINE.0 | DT_END_ELLIPSIS.0);
                let box_rc = r(dpi, 36, 90, 428, 192);
                fill(dc, box_rc, st.theme.field);
                frame(dc, box_rc, st.theme.track_border);
            }
            Page::Location => {
                draw_text(
                    dc,
                    st.body_font,
                    st.theme.text,
                    r(dpi, 36, 70, 428, 50),
                    "Setup will install Com in the following folder. To install in a different folder, click Browse and select another folder. Click Next to continue.",
                    DT_WORDBREAK.0,
                );
                let group = r(dpi, 36, 134, 428, 62);
                frame(dc, group, st.theme.line);
                let mut sz = windows::Win32::Foundation::SIZE::default();
                let lbl = wide("Destination Folder");
                unsafe {
                    let old = SelectObject(dc, st.body_font);
                    let _ = GetTextExtentPoint32W(dc, &lbl[..lbl.len() - 1], &mut sz);
                    SelectObject(dc, old);
                }
                let lrc = RECT {
                    left: group.left + s(dpi, 8),
                    top: group.top - sz.cy / 2,
                    right: group.left + s(dpi, 8) + sz.cx + s(dpi, 6),
                    bottom: group.top + sz.cy / 2 + 1,
                };
                fill(dc, lrc, st.theme.content);
                draw_text(dc, st.body_font, st.theme.text, RECT { left: lrc.left + s(dpi, 3), ..lrc }, "Destination Folder", DT_SINGLELINE.0);
                draw_text(dc, st.body_font, st.theme.text, r(dpi, 36, 212, 428, 18), &st.space_required, DT_SINGLELINE.0);
                draw_text(dc, st.body_font, st.theme.text, r(dpi, 36, 232, 428, 18), &st.space_available, DT_SINGLELINE.0);
            }
            Page::Options => {
                draw_text(
                    dc,
                    st.body_font,
                    st.theme.text,
                    r(dpi, 36, 70, 428, 40),
                    "Select the additional tasks you would like Setup to perform while installing Com, then click Install.",
                    DT_WORDBREAK.0,
                );
            }
            Page::Install => {
                draw_text(dc, st.body_font, st.theme.text, r(dpi, 36, 70, 428, 18), &st.status, DT_SINGLELINE.0 | DT_END_ELLIPSIS.0);
                let track = r(dpi, 36, 92, 428, 16);
                fill(dc, track, st.theme.track);
                frame(dc, track, st.theme.track_border);
                let right = track.left + 1 + ((track.right - track.left - 2) * st.progress / 100);
                if right > track.left + 1 {
                    fill(dc, RECT { left: track.left + 1, top: track.top + 1, right, bottom: track.bottom - 1 }, st.theme.accent);
                }
            }
            _ => {}
        }
    }

    hline(dc, 0, client.right, s(dpi, K_BAND), st.theme.line);
    hline(dc, 0, client.right, s(dpi, K_BAND) + 1, st.theme.line_light);
}

unsafe extern "system" fn check_proc(hwnd: HWND, msg: u32, wp: WPARAM, lp: LPARAM) -> LRESULT {
    match msg {
        m if m == BM_GETCHECK => LRESULT(if (GetWindowLongPtrW(hwnd, GWLP_USERDATA) & 1) != 0 { 1 } else { 0 }),
        m if m == BM_SETCHECK => {
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, if wp.0 == 1 { 1 } else { 0 });
            let _ = InvalidateRect(hwnd, None, false);
            LRESULT(0)
        }
        WM_GETDLGCODE => LRESULT(DLGC_BUTTON as isize),
        WM_SETFOCUS | WM_KILLFOCUS | WM_ENABLE | WM_SETTEXT => {
            let r = DefWindowProcW(hwnd, msg, wp, lp);
            let _ = InvalidateRect(hwnd, None, false);
            r
        }
        WM_LBUTTONDOWN => {
            let _ = SetFocus(hwnd);
            SetCapture(hwnd);
            LRESULT(0)
        }
        WM_LBUTTONUP => {
            let _ = ReleaseCapture();
            let mut rc = RECT::default();
            let _ = GetClientRect(hwnd, &mut rc);
            let pt = POINT {
                x: (lp.0 & 0xffff) as i16 as i32,
                y: ((lp.0 >> 16) & 0xffff) as i16 as i32,
            };
            if pt.x >= rc.left && pt.x <= rc.right && pt.y >= rc.top && pt.y <= rc.bottom && IsWindowEnabled(hwnd).as_bool() {
                let _ = SendMessageW(hwnd, WM_USER, WPARAM(0), LPARAM(0));
            }
            LRESULT(0)
        }
        WM_USER => {
            let cur = GetWindowLongPtrW(hwnd, GWLP_USERDATA) & 1;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, cur ^ 1);
            let _ = InvalidateRect(hwnd, None, false);
            let id = GetDlgCtrlID(hwnd) as usize;
            let _ = SendMessageW(GetParent(hwnd).unwrap_or_default(), WM_COMMAND, WPARAM(id | ((BN_CLICKED as usize) << 16)), LPARAM(hwnd.0 as isize));
            LRESULT(0)
        }
        WM_KEYUP => {
            if wp.0 == VK_SPACE.0 as usize && IsWindowEnabled(hwnd).as_bool() {
                let _ = SendMessageW(hwnd, WM_USER, WPARAM(0), LPARAM(0));
            }
            LRESULT(0)
        }
        WM_ERASEBKGND => LRESULT(1),
        WM_PAINT => {
            let mut ps = PAINTSTRUCT::default();
            let target = BeginPaint(hwnd, &mut ps);
            let mut rc = RECT::default();
            let _ = GetClientRect(hwnd, &mut rc);
            let dc = CreateCompatibleDC(target);
            let bmp = CreateCompatibleBitmap(target, rc.right, rc.bottom);
            let old_bmp = SelectObject(dc, bmp);

            if let Some(st) = state_ref() {
                let mut pts = [POINT { x: rc.left, y: rc.top }, POINT { x: rc.right, y: rc.bottom }];
                MapWindowPoints(hwnd, st.hwnd, &mut pts);
                let mapped_top = pts[0].y;
                let bg = if mapped_top >= s(st.dpi, K_BAND) {
                    st.theme.content
                } else if st.page == Page::Welcome || st.page == Page::Finish || mapped_top < s(st.dpi, K_HEADER) {
                    st.theme.panel
                } else {
                    st.theme.content
                };
                fill(dc, rc, bg);
                let checked = (GetWindowLongPtrW(hwnd, GWLP_USERDATA) & 1) != 0;
                let bsz = s(st.dpi, 14);
                let brc = RECT { left: 0, top: (rc.bottom - bsz) / 2, right: bsz, bottom: (rc.bottom - bsz) / 2 + bsz };
                if checked {
                    fill(dc, brc, st.theme.accent);
                    let pen = CreatePen(PS_SOLID, s(st.dpi, 2).max(1), windows::Win32::Foundation::COLORREF(st.theme.check));
                    let old_pen = SelectObject(dc, pen);
                    let _ = MoveToEx(dc, brc.left + bsz * 3 / 14, brc.top + bsz * 7 / 14, None);
                    let _ = LineTo(dc, brc.left + bsz * 6 / 14, brc.top + bsz * 10 / 14);
                    let _ = LineTo(dc, brc.left + bsz * 11 / 14, brc.top + bsz * 4 / 14);
                    SelectObject(dc, old_pen);
                    let _ = DeleteObject(pen);
                } else {
                    fill(dc, brc, st.theme.field);
                    frame(dc, brc, st.theme.box_border);
                }

                let mut lbl = [0u16; 256];
                let len = GetWindowTextW(hwnd, &mut lbl) as usize;
                let trc = RECT { left: bsz + s(st.dpi, 8), top: 0, right: rc.right, bottom: rc.bottom };
                let old_f = SelectObject(dc, st.body_font);
                SetBkMode(dc, TRANSPARENT);
                let tc = if IsWindowEnabled(hwnd).as_bool() { st.theme.text } else { st.theme.line };
                SetTextColor(dc, windows::Win32::Foundation::COLORREF(tc));
                let mut trc_mut = trc;
                DrawTextW(dc, &mut lbl[..len], &mut trc_mut, DT_SINGLELINE | DT_VCENTER);
                if st.keyboard_cues && GetFocus() == hwnd {
                    let mut mrc = trc;
                    DrawTextW(dc, &mut lbl[..len], &mut mrc, DT_SINGLELINE | DT_VCENTER | DT_CALCRECT);
                    let h = mrc.bottom - mrc.top;
                    let frc = RECT { left: trc.left - 2, top: (rc.bottom - h) / 2 - 1, right: mrc.right + 2, bottom: (rc.bottom + h) / 2 + 1 };
                    SetTextColor(dc, windows::Win32::Foundation::COLORREF(st.theme.text));
                    let _ = DrawFocusRect(dc, &frc);
                }
                SelectObject(dc, old_f);
            }

            let _ = BitBlt(target, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
            SelectObject(dc, old_bmp);
            let _ = DeleteObject(bmp);
            let _ = DeleteDC(dc);
            let _ = EndPaint(hwnd, &ps);
            LRESULT(0)
        }
        _ => DefWindowProcW(hwnd, msg, wp, lp),
    }
}

fn browse_folder(owner: HWND, path_edit: HWND) {
    unsafe {
        let Ok(picker): Result<IFileOpenDialog, _> = CoCreateInstance(&windows::Win32::UI::Shell::FileOpenDialog, None, CLSCTX_INPROC_SERVER) else {
            return;
        };
        if let Ok(opts) = picker.GetOptions() {
            let _ = picker.SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
        }
        let title = wide("Select the folder to install Com in");
        let _ = picker.SetTitle(PCWSTR(title.as_ptr()));
        if picker.Show(owner).is_err() {
            return;
        }
        let Ok(item): Result<IShellItem, _> = picker.GetResult() else {
            return;
        };
        let Ok(raw) = item.GetDisplayName(SIGDN_FILESYSPATH) else {
            return;
        };
        let mut chosen = raw.to_string().unwrap_or_default();
        CoTaskMemFree(Some(raw.0 as *const _));
        while chosen.ends_with('\\') {
            chosen.pop();
        }
        let leaf = Path::new(&chosen).file_name().and_then(|s| s.to_str()).unwrap_or("");
        if !leaf.eq_ignore_ascii_case(version::INSTALL_DIR_NAME) {
            chosen.push('\\');
            chosen.push_str(version::INSTALL_DIR_NAME);
        }
        let w = wide(&chosen);
        let _ = SetWindowTextW(path_edit, PCWSTR(w.as_ptr()));
    }
}

fn make_ctrl(hwnd: HWND, font: HFONT, cls: &str, label: &str, style: u32, ex_style: u32, id: i32, rc: RECT) -> HWND {
    let hinst = unsafe { GetModuleHandleW(None).unwrap_or_default() };
    let c = wide(cls);
    let l = wide(label);
    let ctrl = unsafe {
        CreateWindowExW(
            windows::Win32::UI::WindowsAndMessaging::WINDOW_EX_STYLE(ex_style),
            PCWSTR(c.as_ptr()),
            PCWSTR(l.as_ptr()),
            windows::Win32::UI::WindowsAndMessaging::WINDOW_STYLE(WS_CHILD.0 | style),
            rc.left,
            rc.top,
            rc.right - rc.left,
            rc.bottom - rc.top,
            hwnd,
            windows::Win32::UI::WindowsAndMessaging::HMENU(id as *mut _),
            hinst,
            None,
        )
        .unwrap_or_default()
    };
    unsafe { let _ = SendMessageW(ctrl, WM_SETFONT, WPARAM(font.0 as usize), LPARAM(1)); }
    ctrl
}

fn create_controls(st: &mut State) {
    let dpi = st.dpi;
    let mut lic_rc = r(dpi, 36, 90, 428, 192);
    lic_rc.left += 1;
    lic_rc.top += 1;
    lic_rc.right -= 1;
    lic_rc.bottom -= 1;
    st.license_edit = make_ctrl(
        st.hwnd,
        st.body_font,
        "EDIT",
        "Loading latest license from GitHub...",
        ES_MULTILINE as u32 | ES_READONLY as u32 | ES_AUTOVSCROLL as u32 | WS_VSCROLL.0 | WS_TABSTOP.0,
        0,
        ID_LICENSE,
        lic_rc,
    );
    unsafe {
        let _ = SendMessageW(st.license_edit, EM_SETLIMITTEXT, WPARAM(0), LPARAM(0));
        let mut inner = RECT::default();
        let _ = GetClientRect(st.license_edit, &mut inner);
        inner.left += s(dpi, 6);
        inner.top += s(dpi, 4);
        inner.right -= s(dpi, 4);
        let _ = SendMessageW(st.license_edit, EM_SETRECTNP, WPARAM(0), LPARAM(&inner as *const _ as isize));
    }
    st.accept_check = make_ctrl(st.hwnd, st.body_font, CHECK_CLASS, "I accept the terms of the License Agreement", WS_TABSTOP.0, 0, ID_ACCEPT, r(dpi, 36, 292, 336, 22));
    st.retry_button = make_ctrl(st.hwnd, st.body_font, "BUTTON", "&Retry", BS_PUSHBUTTON as u32 | WS_TABSTOP.0, 0, ID_RETRY, r(dpi, 382, 290, 82, 25));

    st.path_edit = make_ctrl(st.hwnd, st.body_font, "EDIT", "", ES_AUTOHSCROLL as u32 | WS_TABSTOP.0, WS_EX_CLIENTEDGE.0, ID_PATH, r(dpi, 50, 154, 310, 24));
    st.browse_button = make_ctrl(st.hwnd, st.body_font, "BUTTON", "B&rowse...", BS_PUSHBUTTON as u32 | WS_TABSTOP.0, 0, ID_BROWSE, r(dpi, 370, 153, 82, 26));

    st.start_menu_check = make_ctrl(st.hwnd, st.body_font, CHECK_CLASS, "Create a Start Menu shortcut", WS_TABSTOP.0, 0, ID_STARTMENU, r(dpi, 48, 116, 400, 22));
    st.desktop_check = make_ctrl(st.hwnd, st.body_font, CHECK_CLASS, "Create a Desktop shortcut", WS_TABSTOP.0, 0, ID_DESKTOP, r(dpi, 48, 142, 400, 22));
    unsafe {
        let _ = SendMessageW(st.start_menu_check, BM_SETCHECK, WPARAM(1), LPARAM(0));
        let _ = SendMessageW(st.desktop_check, BM_SETCHECK, WPARAM(1), LPARAM(0));
    }

    st.details_list = make_ctrl(st.hwnd, st.body_font, "LISTBOX", "", LBS_NOINTEGRALHEIGHT as u32 | LBS_NOSEL as u32 | WS_VSCROLL.0, WS_EX_CLIENTEDGE.0, ID_DETAILS, r(dpi, 36, 118, 428, 206));

    st.launch_check = make_ctrl(st.hwnd, st.body_font, CHECK_CLASS, &format!("Launch Com {}", version::APP_VERSION), WS_TABSTOP.0, 0, ID_LAUNCH, r(dpi, 176, 200, 300, 22));
    unsafe { let _ = SendMessageW(st.launch_check, BM_SETCHECK, WPARAM(1), LPARAM(0)); }

    st.back_button = make_ctrl(st.hwnd, st.body_font, "BUTTON", "< &Back", BS_PUSHBUTTON as u32 | WS_TABSTOP.0 | WS_VISIBLE.0, 0, ID_BACK, r(dpi, 257, 351, 75, 23));
    st.next_button = make_ctrl(st.hwnd, st.body_font, "BUTTON", "&Next >", BS_DEFPUSHBUTTON as u32 | WS_TABSTOP.0 | WS_VISIBLE.0, 0, ID_NEXT, r(dpi, 332, 351, 75, 23));
    st.cancel_button = make_ctrl(st.hwnd, st.body_font, "BUTTON", "Cancel", BS_PUSHBUTTON as u32 | WS_TABSTOP.0 | WS_VISIBLE.0, 0, ID_CANCEL, r(dpi, 414, 351, 75, 23));

    let def = wide(&default_dir());
    unsafe { let _ = SetWindowTextW(st.path_edit, PCWSTR(def.as_ptr())); }
    update_space(st);
}

fn on_command(id: i32, code: u16) {
    let Some(st) = (unsafe { state_mut() }) else {
        return;
    };
    match id {
        ID_NEXT => {
            if !unsafe { IsWindowEnabled(st.next_button) }.as_bool() {
                return;
            }
            match st.page {
                Page::Welcome => show_page(st, Page::License),
                Page::License if st.license_ready && is_checked(st.accept_check) => show_page(st, Page::Location),
                Page::Location => {
                    let mut buf = [0u16; 520];
                    let n = unsafe { GetWindowTextW(st.path_edit, &mut buf) } as usize;
                    let dir = String::from_utf16_lossy(&buf[..n]).trim_end_matches(['\\', ' ']).to_string();
                    if dir.len() < 3 || !Path::new(&dir).is_absolute() || dir.contains(['*', '?', '"', '<', '>', '|']) || Path::new(&dir).parent().is_none() {
                        msgbox(st.hwnd, "Please choose a valid folder to install Com in.", TITLE, MB_OK.0 | MB_ICONWARNING.0);
                        return;
                    }
                    st.install_dir = dir;
                    show_page(st, Page::Options);
                }
                Page::Options => {
                    st.start_menu = is_checked(st.start_menu_check);
                    st.desktop = is_checked(st.desktop_check);
                    st.installing = true;
                    st.progress = 0;
                    st.status = "Preparing...".to_string();
                    let hwnd = st.hwnd;
                    let dir = st.install_dir.clone();
                    let sm = st.start_menu;
                    let dk = st.desktop;
                    let lic = st.license_text.clone();
                    show_page(st, Page::Install);
                    spawn_install(hwnd, dir, sm, dk, false, 0, lic);
                }
                Page::Finish => {
                    let launch = is_checked(st.launch_check);
                    let dir = st.install_dir.clone();
                    unsafe { let _ = DestroyWindow(st.hwnd); }
                    if launch {
                        launch_com(&dir);
                    }
                }
                _ => {}
            }
        }
        ID_BACK => match st.page {
            Page::License => show_page(st, Page::Welcome),
            Page::Location => show_page(st, Page::License),
            Page::Options => show_page(st, Page::Location),
            _ => {}
        },
        ID_CANCEL => {
            if st.installing {
                return;
            }
            if st.page == Page::Finish {
                let launch = is_checked(st.launch_check);
                let dir = st.install_dir.clone();
                unsafe { let _ = DestroyWindow(st.hwnd); }
                if launch {
                    launch_com(&dir);
                }
            } else if st.failed || msgbox(st.hwnd, "Are you sure you want to quit Com Setup?", TITLE, MB_YESNO.0 | MB_ICONQUESTION.0) == IDYES.0 {
                let relaunch = st.update_mode && Path::new(&format!("{}\\{}", st.install_dir, version::EXE_NAME)).exists();
                let dir = st.install_dir.clone();
                unsafe { let _ = DestroyWindow(st.hwnd); }
                if relaunch {
                    launch_com(&dir);
                }
            }
        }
        ID_ACCEPT if code == BN_CLICKED as u16 => {
            let en = st.license_ready && is_checked(st.accept_check);
            unsafe { let _ = EnableWindow(st.next_button, en); }
        }
        ID_RETRY if code == BN_CLICKED as u16 => {
            st.license_loading = true;
            st.license_ready = false;
            let w = wide("Fetching latest license from GitHub...");
            unsafe { let _ = SetWindowTextW(st.license_edit, PCWSTR(w.as_ptr())); }
            show_page(st, Page::License);
            spawn_license_fetch(st.hwnd);
        }
        ID_BROWSE if code == BN_CLICKED as u16 => {
            browse_folder(st.hwnd, st.path_edit);
        }
        ID_PATH if code == EN_CHANGE as u16 => {
            update_space(st);
        }
        _ => {}
    }
}

unsafe extern "system" fn wnd_proc(hwnd: HWND, msg: u32, wp: WPARAM, lp: LPARAM) -> LRESULT {
    match msg {
        WM_CREATE => {
            if let Some(st) = state_mut() {
                st.hwnd = hwnd;
                create_controls(st);
                apply_theme(st);
                if st.update_mode {
                    st.install_dir = default_dir();
                    st.start_menu = Path::new(&start_menu_shortcut()).exists();
                    st.desktop = Path::new(&desktop_shortcut()).exists();
                    st.installing = true;
                    st.progress = 0;
                    st.status = "Preparing...".to_string();
                    show_page(st, Page::Install);
                    spawn_install(hwnd, st.install_dir.clone(), st.start_menu, st.desktop, true, st.update_pid, String::new());
                } else {
                    st.license_loading = true;
                    show_page(st, Page::Welcome);
                    spawn_license_fetch(hwnd);
                }
            }
            LRESULT(0)
        }
        WM_GETFONT => LRESULT(state_ref().map(|s| s.body_font.0 as isize).unwrap_or(0)),
        DM_GETDEFID => LRESULT(((ID_NEXT as usize) | (0x534b << 16)) as isize),
        WM_ERASEBKGND => LRESULT(1),
        WM_PAINT => {
            let mut ps = PAINTSTRUCT::default();
            let target = BeginPaint(hwnd, &mut ps);
            let mut rc = RECT::default();
            let _ = GetClientRect(hwnd, &mut rc);
            let dc = CreateCompatibleDC(target);
            let bmp = CreateCompatibleBitmap(target, rc.right, rc.bottom);
            let old = SelectObject(dc, bmp);
            if let Some(st) = state_ref() {
                paint(st, dc);
            }
            let _ = BitBlt(target, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
            SelectObject(dc, old);
            let _ = DeleteObject(bmp);
            let _ = DeleteDC(dc);
            let _ = EndPaint(hwnd, &ps);
            LRESULT(0)
        }
        WM_CTLCOLOREDIT | WM_CTLCOLORLISTBOX | WM_CTLCOLORSTATIC => {
            let dc = HDC(wp.0 as *mut _);
            if let Some(st) = state_ref() {
                SetTextColor(dc, windows::Win32::Foundation::COLORREF(st.theme.field_text));
                SetBkColor(dc, windows::Win32::Foundation::COLORREF(st.theme.field));
                LRESULT(st.theme.field_brush.0 as isize)
            } else {
                LRESULT(0)
            }
        }
        WM_CTLCOLORBTN => LRESULT(state_ref().map(|s| s.theme.content_brush.0 as isize).unwrap_or(0)),
        WM_COMMAND => {
            on_command((wp.0 & 0xffff) as i32, ((wp.0 >> 16) & 0xffff) as u16);
            LRESULT(0)
        }
        WM_LICENSE_DONE => {
            let res = *Box::from_raw(lp.0 as *mut Result<String, String>);
            if let Some(st) = state_mut() {
                st.license_loading = false;
                match res {
                    Ok(text) => {
                        let shown = normalize_crlf_utf8(&text);
                        st.license_text = text;
                        st.license_ready = true;
                        let w = wide(&shown);
                        let _ = SetWindowTextW(st.license_edit, PCWSTR(w.as_ptr()));
                        let _ = SendMessageW(st.license_edit, EM_SETSEL, WPARAM(0), LPARAM(0));
                    }
                    Err(err) => {
                        st.license_ready = false;
                        let w = wide(&format!(
                            "Failed to download the latest license from:\r\n{}\r\n\r\n{}\r\n\r\nPlease check your internet connection and click Retry.",
                            version::LICENSE_RAW_URL, err
                        ));
                        let _ = SetWindowTextW(st.license_edit, PCWSTR(w.as_ptr()));
                    }
                }
                if st.page == Page::License {
                    show_page(st, Page::License);
                }
            }
            LRESULT(0)
        }
        WM_INSTALL_STATUS => {
            let text = *Box::from_raw(lp.0 as *mut String);
            if let Some(st) = state_mut() {
                st.status = text.clone();
                st.progress = wp.0 as i32;
                let w = wide(&text);
                let idx = SendMessageW(st.details_list, LB_ADDSTRING, WPARAM(0), LPARAM(w.as_ptr() as isize));
                let _ = SendMessageW(st.details_list, LB_SETTOPINDEX, WPARAM(idx.0 as usize), LPARAM(0));
                let rc = r(st.dpi, 36, 66, 428, 46);
                let _ = InvalidateRect(hwnd, Some(&rc), false);
            }
            LRESULT(0)
        }
        WM_INSTALL_DONE => {
            let err = *Box::from_raw(lp.0 as *mut String);
            let ok = wp.0 != 0;
            if let Some(st) = state_mut() {
                st.installing = false;
                if ok {
                    st.installed = true;
                    if st.update_mode {
                        SetTimer(hwnd, ID_UPDATE_TIMER, 800, None);
                    } else {
                        show_page(st, Page::Finish);
                    }
                } else {
                    st.failed = true;
                    st.status = "Installation failed".to_string();
                    let w = wide(&err);
                    let _ = SendMessageW(st.details_list, LB_ADDSTRING, WPARAM(0), LPARAM(w.as_ptr() as isize));
                    let _ = EnableWindow(st.cancel_button, true);
                    let cl = wide("&Close");
                    let _ = SetWindowTextW(st.cancel_button, PCWSTR(cl.as_ptr()));
                    let _ = InvalidateRect(hwnd, None, false);
                    msgbox(hwnd, &err, TITLE, MB_OK.0 | MB_ICONERROR.0);
                }
            }
            LRESULT(0)
        }
        WM_TIMER => {
            if wp.0 == ID_UPDATE_TIMER {
                let _ = KillTimer(hwnd, ID_UPDATE_TIMER);
                let dir = state_ref().map(|s| s.install_dir.clone()).unwrap_or_default();
                let _ = DestroyWindow(hwnd);
                launch_com(&dir);
                return LRESULT(0);
            }
            LRESULT(0)
        }
        WM_SETTINGCHANGE | WM_THEMECHANGED | WM_SYSCOLORCHANGE => {
            if let Some(st) = state_mut() {
                apply_theme(st);
            }
            LRESULT(0)
        }
        WM_CLOSE => {
            on_command(ID_CANCEL, 0);
            LRESULT(0)
        }
        WM_DESTROY => {
            PostQuitMessage(0);
            LRESULT(0)
        }
        _ => {
            let _ = HTCLIENT;
            DefWindowProcW(hwnd, msg, wp, lp)
        }
    }
}

fn create_fonts(dpi: i32) -> (HFONT, HFONT, HFONT) {
    unsafe {
        let mut ncm = NONCLIENTMETRICSW {
            cbSize: std::mem::size_of::<NONCLIENTMETRICSW>() as u32,
            ..Default::default()
        };
        let _ = SystemParametersInfoW(
            SPI_GETNONCLIENTMETRICS,
            ncm.cbSize,
            Some(&mut ncm as *mut _ as *mut _),
            SYSTEM_PARAMETERS_INFO_UPDATE_FLAGS(0),
        );
        let mut lf = ncm.lfMessageFont;
        let body = CreateFontIndirectW(&lf);
        lf.lfWeight = FW_BOLD.0 as i32;
        let bold = CreateFontIndirectW(&lf);
        let title = CreateFontW(
            -(12 * dpi / 72),
            0,
            0,
            0,
            FW_BOLD.0 as i32,
            0,
            0,
            0,
            DEFAULT_CHARSET.0 as u32,
            0,
            0,
            CLEARTYPE_QUALITY.0 as u32,
            0,
            PCWSTR(lf.lfFaceName.as_ptr()),
        );
        (body, bold, title)
    }
}

fn run_uninstaller(dir: &str) -> i32 {
    if msgbox(HWND::default(), "Are you sure you want to completely remove Com and all of its components?", "Com Uninstall", MB_YESNO.0 | MB_ICONQUESTION.0) != IDYES.0 {
        return 1;
    }
    if !close_com(HWND::default(), false, 0) {
        return 1;
    }
    delete_file_retry(&Path::new(dir).join(version::EXE_NAME));
    delete_file_retry(&Path::new(dir).join(version::UNINSTALL_EXE_NAME));
    delete_file_retry(&Path::new(dir).join("LICENSE.txt"));
    for _ in 0..10 {
        if fs::remove_dir(dir).is_ok() || !Path::new(dir).exists() {
            break;
        }
        thread::sleep(std::time::Duration::from_millis(150));
    }
    let _ = fs::remove_file(start_menu_shortcut());
    let _ = fs::remove_file(desktop_shortcut());
    unsafe {
        let uk = wide(version::UNINSTALL_REG_KEY);
        let ak = wide(version::APP_REG_KEY);
        let _ = RegDeleteKeyExW(HKEY_LOCAL_MACHINE, PCWSTR(uk.as_ptr()), KEY_WOW64_64KEY.0, 0);
        let _ = RegDeleteKeyExW(HKEY_LOCAL_MACHINE, PCWSTR(ak.as_ptr()), KEY_WOW64_64KEY.0, 0);
    }
    let data = paths::data_root();
    if data.exists() {
        let q = format!(
            "Do you also want to remove the Com user data?\n\nThis deletes saved settings, accounts, versions, worlds, and JRE in:\n{}",
            data.display()
        );
        if msgbox(HWND::default(), &q, "Com Uninstall", MB_YESNO.0 | MB_ICONQUESTION.0 | MB_DEFBUTTON2.0) == IDYES.0 {
            let _ = fs::remove_dir_all(&data);
        }
    }
    unsafe { SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, None, None); }
    msgbox(HWND::default(), "Com was successfully removed from your computer.", "Com Uninstall", MB_OK.0 | MB_ICONINFORMATION.0);
    0
}

fn start_uninstall() -> i32 {
    let self_exe = self_path();
    let mut dir = reg_read_sz(HKEY_LOCAL_MACHINE, version::APP_REG_KEY, "InstallPath");
    if dir.is_empty() {
        dir = Path::new(&self_exe).parent().map(|p| p.display().to_string()).unwrap_or_default();
    }
    let copy = env::temp_dir().join(format!("Com-Uninstall-{}.exe", std::process::id()));
    if fs::copy(&self_exe, &copy).is_err() {
        return run_uninstaller(&dir);
    }
    let cmd = format!("\"{}\" /uninstall-from \"{}\"", copy.display(), dir);
    let mut cmd_w = wide(&cmd);
    let exe_w = wide(&copy.display().to_string());
    let si = STARTUPINFOW {
        cb: std::mem::size_of::<STARTUPINFOW>() as u32,
        ..Default::default()
    };
    let mut pi = PROCESS_INFORMATION::default();
    unsafe {
        if CreateProcessW(PCWSTR(exe_w.as_ptr()), PWSTR(cmd_w.as_mut_ptr()), None, None, false, Default::default(), None, None, &si, &mut pi).is_ok() {
            let _ = CloseHandle(pi.hThread);
            let _ = CloseHandle(pi.hProcess);
            return 0;
        }
    }
    let _ = fs::remove_file(&copy);
    run_uninstaller(&dir)
}

fn run_installer(update_mode: bool, update_pid: u32) -> i32 {
    let hinst = unsafe { GetModuleHandleW(None).unwrap_or_default() };
    let dpi = unsafe {
        let dc = GetDC(HWND::default());
        let v = GetDeviceCaps(dc, LOGPIXELSY);
        ReleaseDC(HWND::default(), dc);
        if v > 0 { v } else { 96 }
    };
    let allow_dark_fn = init_dark_mode();
    let (body_font, bold_font, title_font) = create_fonts(dpi);
    let app_icon = unsafe {
        LoadImageW(hinst, PCWSTR(IDI_LOGO as *const u16), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR)
            .map(|h| HICON(h.0))
            .unwrap_or_default()
    };
    let app_icon_small = unsafe {
        LoadImageW(hinst, PCWSTR(IDI_COM as *const u16), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR)
            .map(|h| HICON(h.0))
            .unwrap_or_default()
    };
    let header_size = s(dpi, 49);
    let header_bgra = image_scale::decode_png_bgra_sized(LOGO_BG_PNG, header_size as u32, header_size as u32);
    let watermark = make_watermark(s(dpi, K_WATERMARK), s(dpi, K_BAND));

    let mut st = Box::new(State {
        hwnd: HWND::default(),
        dpi,
        page: Page::Welcome,
        theme: Theme::default(),
        body_font,
        bold_font,
        title_font,
        header_size,
        header_bgra,
        watermark,
        license_edit: HWND::default(),
        accept_check: HWND::default(),
        retry_button: HWND::default(),
        path_edit: HWND::default(),
        browse_button: HWND::default(),
        start_menu_check: HWND::default(),
        desktop_check: HWND::default(),
        details_list: HWND::default(),
        launch_check: HWND::default(),
        back_button: HWND::default(),
        next_button: HWND::default(),
        cancel_button: HWND::default(),
        install_dir: default_dir(),
        space_required: String::new(),
        space_available: String::new(),
        status: "Preparing...".to_string(),
        progress: 0,
        start_menu: true,
        desktop: true,
        update_mode,
        update_pid,
        installing: false,
        installed: false,
        failed: false,
        keyboard_cues: false,
        license_loading: false,
        license_ready: false,
        license_text: String::new(),
        allow_dark_fn,
    });
    apply_theme(&mut st);
    STATE_PTR.store(Box::into_raw(st), Ordering::Relaxed);

    let chk_cls = wide(CHECK_CLASS);
    let win_cls = wide(WINDOW_CLASS);
    let title = wide(TITLE);

    unsafe {
        let wc_chk = WNDCLASSEXW {
            cbSize: std::mem::size_of::<WNDCLASSEXW>() as u32,
            style: CS_HREDRAW | CS_VREDRAW,
            lpfnWndProc: Some(check_proc),
            hInstance: hinst.into(),
            hCursor: LoadCursorW(None, IDC_ARROW).unwrap_or_default(),
            lpszClassName: PCWSTR(chk_cls.as_ptr()),
            ..Default::default()
        };
        RegisterClassExW(&wc_chk);

        let wc = WNDCLASSEXW {
            cbSize: std::mem::size_of::<WNDCLASSEXW>() as u32,
            lpfnWndProc: Some(wnd_proc),
            hInstance: hinst.into(),
            hIcon: app_icon,
            hIconSm: app_icon_small,
            hCursor: LoadCursorW(None, IDC_ARROW).unwrap_or_default(),
            lpszClassName: PCWSTR(win_cls.as_ptr()),
            ..Default::default()
        };
        RegisterClassExW(&wc);

        let style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
        let ex_style = WS_EX_CONTROLPARENT;
        let mut rc = RECT { left: 0, top: 0, right: s(dpi, K_WIDTH), bottom: s(dpi, K_HEIGHT) };
        let _ = AdjustWindowRectEx(&mut rc, style, false, ex_style);
        let w = rc.right - rc.left;
        let h = rc.bottom - rc.top;
        let mut work = RECT::default();
        let _ = SystemParametersInfoW(SPI_GETWORKAREA, 0, Some(&mut work as *mut _ as *mut _), SYSTEM_PARAMETERS_INFO_UPDATE_FLAGS(0));
        let x = work.left + (work.right - work.left - w) / 2;
        let y = work.top + (work.bottom - work.top - h) / 2;

        let Ok(hwnd) = CreateWindowExW(ex_style, PCWSTR(win_cls.as_ptr()), PCWSTR(title.as_ptr()), style, x, y, w, h, None, None, hinst, None) else {
            return 1;
        };
        let _ = SendMessageW(hwnd, WM_SETICON, WPARAM(1), LPARAM(app_icon.0 as isize));
        let _ = SendMessageW(hwnd, WM_SETICON, WPARAM(0), LPARAM(app_icon_small.0 as isize));
        let _ = ShowWindow(hwnd, SW_SHOWNORMAL);
        let _ = UpdateWindow(hwnd);

        let mut msg = MSG::default();
        while GetMessageW(&mut msg, None, 0, 0).as_bool() {
            if msg.message == WM_KEYDOWN
                && (msg.wParam.0 == VK_TAB.0 as usize
                    || msg.wParam.0 == VK_LEFT.0 as usize
                    || msg.wParam.0 == VK_RIGHT.0 as usize
                    || msg.wParam.0 == VK_UP.0 as usize
                    || msg.wParam.0 == VK_DOWN.0 as usize)
            {
                if let Some(st) = state_mut() {
                    st.keyboard_cues = true;
                }
            }
            let scroll_lic = state_ref().and_then(|st| {
                if msg.message == WM_KEYDOWN && st.page == Page::License && GetFocus() != st.license_edit {
                    if msg.wParam.0 == VK_NEXT.0 as usize {
                        return Some((st.license_edit, SB_PAGEDOWN));
                    } else if msg.wParam.0 == VK_PRIOR.0 as usize {
                        return Some((st.license_edit, SB_PAGEUP));
                    }
                }
                None
            });
            if let Some((le, dir)) = scroll_lic {
                let _ = SendMessageW(le, EM_SCROLL, WPARAM(dir.0 as usize), LPARAM(0));
                continue;
            }
            if !IsDialogMessageW(hwnd, &msg).as_bool() {
                let _ = TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }

        let ptr = STATE_PTR.swap(ptr::null_mut(), Ordering::Relaxed);
        if !ptr.is_null() {
            let st = Box::from_raw(ptr);
            let _ = DeleteObject(st.watermark);
            let _ = DeleteObject(st.body_font);
            let _ = DeleteObject(st.bold_font);
            let _ = DeleteObject(st.title_font);
            return if st.installed { 0 } else { 1 };
        }
    }
    1
}

fn main() {
    unsafe {
        let _ = CoInitializeEx(None, COINIT_APARTMENTTHREADED);
        let icc = INITCOMMONCONTROLSEX {
            dwSize: std::mem::size_of::<INITCOMMONCONTROLSEX>() as u32,
            dwICC: ICC_STANDARD_CLASSES,
        };
        let _ = InitCommonControlsEx(&icc);
    }

    let args: Vec<String> = env::args().collect();
    let self_exe = self_path();
    let name = Path::new(&self_exe).file_name().and_then(|s| s.to_str()).unwrap_or("");

    let code = if args.len() >= 3 && args[1].eq_ignore_ascii_case("/uninstall-from") {
        let c = run_uninstaller(&args[2]);
        delete_self_soon(&self_exe);
        c
    } else if (args.len() >= 2 && args[1].eq_ignore_ascii_case("/uninstall")) || name.eq_ignore_ascii_case(version::UNINSTALL_EXE_NAME) {
        start_uninstall()
    } else if args.len() >= 3 && args[1].eq_ignore_ascii_case("/update") {
        let pid = args[2].parse::<u32>().unwrap_or(0);
        let c = run_installer(true, pid);
        delete_self_soon(&self_exe);
        c
    } else {
        run_installer(false, 0)
    };

    unsafe { CoUninitialize() };
    std::process::exit(code);
}