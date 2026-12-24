use windows::core::{PCWSTR, PWSTR};
use windows::Win32::Foundation::HWND;
use windows::Win32::Graphics::Gdi::{GetDC, GetDeviceCaps, ReleaseDC, LOGPIXELSY};
use windows::Win32::System::LibraryLoader::{GetProcAddress, LoadLibraryExW, LOAD_LIBRARY_SEARCH_SYSTEM32};
use windows::Win32::System::Registry::{RegGetValueW, HKEY_CURRENT_USER, RRF_RT_REG_DWORD};
use windows::Win32::UI::Accessibility::{HCF_HIGHCONTRASTON, HIGHCONTRASTW};
use windows::Win32::UI::HiDpi::GetDpiForWindow;
use windows::Win32::UI::WindowsAndMessaging::{SystemParametersInfoW, SPI_GETHIGHCONTRAST, SYSTEM_PARAMETERS_INFO_UPDATE_FLAGS};

pub fn wide(s: &str) -> Vec<u16> {
    s.encode_utf16().chain(std::iter::once(0)).collect()
}

pub fn window_dpi(hwnd: HWND) -> u32 {
    let dpi = unsafe { GetDpiForWindow(hwnd) };
    if dpi >= 96 {
        return dpi;
    }
    unsafe {
        let dc = GetDC(HWND::default());
        let val = GetDeviceCaps(dc, LOGPIXELSY);
        ReleaseDC(HWND::default(), dc);
        if val > 0 { val as u32 } else { 96 }
    }
}

pub fn scale_i32(v: i32, dpi: u32) -> i32 {
    ((v as i64 * dpi as i64 + 48) / 96) as i32
}

pub fn system_uses_dark_mode() -> bool {
    let subkey = wide("Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize");
    let value_name = wide("AppsUseLightTheme");
    let mut val: u32 = 1;
    let mut size: u32 = std::mem::size_of::<u32>() as u32;
    let status = unsafe {
        RegGetValueW(
            HKEY_CURRENT_USER,
            PCWSTR(subkey.as_ptr()),
            PCWSTR(value_name.as_ptr()),
            RRF_RT_REG_DWORD,
            None,
            Some(&mut val as *mut _ as *mut _),
            Some(&mut size),
        )
    };
    if status.is_err() {
        return false;
    }
    let mut hc = HIGHCONTRASTW {
        cbSize: std::mem::size_of::<HIGHCONTRASTW>() as u32,
        dwFlags: Default::default(),
        lpszDefaultScheme: PWSTR::null(),
    };
    let ok = unsafe {
        SystemParametersInfoW(
            SPI_GETHIGHCONTRAST,
            hc.cbSize,
            Some(&mut hc as *mut _ as *mut _),
            SYSTEM_PARAMETERS_INFO_UPDATE_FLAGS(0),
        )
    };
    if ok.is_ok() && (hc.dwFlags.0 & HCF_HIGHCONTRASTON.0) != 0 {
        return false;
    }
    val == 0
}

pub fn sync_menu_theme() {
    let dark = system_uses_dark_mode();
    let lib = wide("uxtheme.dll");
    let ux = unsafe { LoadLibraryExW(PCWSTR(lib.as_ptr()), None, LOAD_LIBRARY_SEARCH_SYSTEM32) };
    let Ok(ux) = ux else {
        return;
    };
    unsafe {
        if let Some(p) = GetProcAddress(ux, PCSTR_ORDINAL(135)) {
            let set_mode: extern "system" fn(i32) -> i32 = std::mem::transmute(p);
            set_mode(if dark { 2 } else { 3 });
        }
        if let Some(p) = GetProcAddress(ux, PCSTR_ORDINAL(136)) {
            let flush: extern "system" fn() = std::mem::transmute(p);
            flush();
        }
        if let Some(p) = GetProcAddress(ux, PCSTR_ORDINAL(104)) {
            let refresh: extern "system" fn() = std::mem::transmute(p);
            refresh();
        }
    }
}

#[allow(non_snake_case)]
fn PCSTR_ORDINAL(ord: usize) -> windows::core::PCSTR {
    windows::core::PCSTR(ord as *const u8)
}