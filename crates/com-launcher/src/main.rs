#![windows_subsystem = "windows"]

mod tray;
mod ui;
mod win;

use std::cell::RefCell;

use com_shared::{paths, version};
use windows::core::PCWSTR;
use windows::Win32::Foundation::{GetLastError, ERROR_ALREADY_EXISTS, HWND, LPARAM, LRESULT, RECT, WPARAM};
use windows::Win32::Graphics::Dwm::{DwmSetWindowAttribute, DWMWA_USE_IMMERSIVE_DARK_MODE, DWMWA_WINDOW_CORNER_PREFERENCE, DWMWCP_ROUND};
use windows::Win32::Graphics::Gdi::InvalidateRect;
use windows::Win32::System::Com::{CoInitializeEx, CoUninitialize, COINIT_APARTMENTTHREADED};
use windows::Win32::System::LibraryLoader::GetModuleHandleW;
use windows::Win32::System::Threading::CreateMutexW;
use windows::Win32::UI::HiDpi::{SetProcessDpiAwarenessContext, DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2};
use windows::Win32::UI::Input::KeyboardAndMouse::{
    GetKeyState, ReleaseCapture, TrackMouseEvent, TME_LEAVE, TRACKMOUSEEVENT, VK_CONTROL,
};
use windows::Win32::UI::WindowsAndMessaging::{
    CreateWindowExW, DefWindowProcW, DestroyWindow, DispatchMessageW, FindWindowW, GetClientRect,
    GetMessageW, LoadCursorW, LoadImageW, PostQuitMessage, RegisterClassExW, SendMessageW,
    SetForegroundWindow, SetWindowPos, ShowWindow, TranslateMessage, CREATESTRUCTW, CS_HREDRAW,
    CS_VREDRAW, CW_USEDEFAULT, HICON, HTCLIENT, HTCAPTION, IDC_ARROW, IMAGE_ICON, LR_DEFAULTCOLOR,
    MSG, SWP_NOZORDER, SW_HIDE, SW_MINIMIZE, SW_RESTORE, SW_SHOW, WM_CLOSE, WM_COMMAND,
    WM_CREATE, WM_DESTROY, WM_DPICHANGED, WM_ERASEBKGND, WM_KEYDOWN, WM_LBUTTONDOWN,
    WM_MOUSEMOVE, WM_NCHITTEST, WM_NCLBUTTONDOWN, WM_PAINT, WM_RBUTTONUP,
    WM_LBUTTONDBLCLK, WM_SETTINGCHANGE, WM_SIZE, WNDCLASSEXW, WS_CLIPCHILDREN, WS_MINIMIZEBOX,
    WS_POPUP, WS_SYSMENU,
};

const WM_MOUSELEAVE: u32 = 0x02A3;

use tray::{Tray, CMD_ABOUT, CMD_HOME, CMD_QUIT, CMD_SERVERS, CMD_SETTINGS, CMD_SHOW, WM_TRAY_ICON};
use ui::{Hit, Renderer, Tab, UiState, BASE_HEIGHT, BASE_WIDTH};
use win::{scale_i32, wide, window_dpi};

const WINDOW_CLASS: &str = "comClientWindow";

struct App {
    dpi: u32,
    state: UiState,
    renderer: Renderer,
    tray: Option<Tray>,
    tracking_mouse: bool,
}

thread_local! {
    static APP: RefCell<Option<App>> = const { RefCell::new(None) };
}

fn show_main(hwnd: HWND) {
    unsafe {
        let _ = ShowWindow(hwnd, SW_SHOW);
        let _ = ShowWindow(hwnd, SW_RESTORE);
        let _ = SetForegroundWindow(hwnd);
    }
}

fn set_tab(hwnd: HWND, tab: Tab) {
    APP.with(|cell| {
        if let Some(app) = cell.borrow_mut().as_mut() {
            app.state.active_tab = tab;
        }
    });
    show_main(hwnd);
    unsafe { let _ = InvalidateRect(hwnd, None, false); }
}

fn dispatch_tray_cmd(hwnd: HWND, cmd: usize) {
    match cmd {
        CMD_HOME => set_tab(hwnd, Tab::Home),
        CMD_SERVERS => set_tab(hwnd, Tab::Servers),
        CMD_SETTINGS => set_tab(hwnd, Tab::Settings),
        CMD_ABOUT => set_tab(hwnd, Tab::About),
        CMD_SHOW => show_main(hwnd),
        CMD_QUIT => unsafe { let _ = DestroyWindow(hwnd); },
        _ => {}
    }
}

unsafe extern "system" fn wnd_proc(hwnd: HWND, msg: u32, wp: WPARAM, lp: LPARAM) -> LRESULT {
    let taskbar_msg = APP.with(|cell| {
        cell.borrow()
            .as_ref()
            .and_then(|a| a.tray.as_ref())
            .map(|t| t.taskbar_created_msg())
            .unwrap_or(0)
    });
    if taskbar_msg != 0 && msg == taskbar_msg {
        APP.with(|cell| {
            if let Some(app) = cell.borrow_mut().as_mut() {
                if let Some(tray) = app.tray.as_mut() {
                    tray.restore();
                }
            }
        });
        return LRESULT(0);
    }

    match msg {
        WM_CREATE => {
            let corner = DWMWCP_ROUND;
            let _ = DwmSetWindowAttribute(
                hwnd,
                DWMWA_WINDOW_CORNER_PREFERENCE,
                &corner as *const _ as *const _,
                std::mem::size_of_val(&corner) as u32,
            );
            let dark: i32 = 1;
            let _ = DwmSetWindowAttribute(
                hwnd,
                DWMWA_USE_IMMERSIVE_DARK_MODE,
                &dark as *const _ as *const _,
                std::mem::size_of_val(&dark) as u32,
            );
            let _ = &*(lp.0 as *const CREATESTRUCTW);
            LRESULT(0)
        }
        WM_ERASEBKGND => LRESULT(1),
        WM_PAINT => {
            let mut ps = windows::Win32::Graphics::Gdi::PAINTSTRUCT::default();
            let _ = windows::Win32::Graphics::Gdi::BeginPaint(hwnd, &mut ps);
            APP.with(|cell| {
                if let Some(app) = cell.borrow_mut().as_mut() {
                    app.renderer.draw(hwnd, app.dpi, &app.state);
                }
            });
            let _ = windows::Win32::Graphics::Gdi::EndPaint(hwnd, &ps);
            LRESULT(0)
        }
        WM_SIZE => {
            let w = (lp.0 & 0xffff) as u32;
            let h = ((lp.0 >> 16) & 0xffff) as u32;
            APP.with(|cell| {
                if let Some(app) = cell.borrow().as_ref() {
                    app.renderer.resize(w, h, app.dpi);
                }
            });
            let _ = InvalidateRect(hwnd, None, false);
            LRESULT(0)
        }
        WM_DPICHANGED => {
            let new_dpi = (wp.0 & 0xffff) as u32;
            let suggested = &*(lp.0 as *const RECT);
            APP.with(|cell| {
                if let Some(app) = cell.borrow_mut().as_mut() {
                    app.dpi = new_dpi.max(96);
                    app.renderer.resize(
                        (suggested.right - suggested.left).max(1) as u32,
                        (suggested.bottom - suggested.top).max(1) as u32,
                        app.dpi,
                    );
                }
            });
            let _ = SetWindowPos(
                hwnd,
                HWND::default(),
                suggested.left,
                suggested.top,
                suggested.right - suggested.left,
                suggested.bottom - suggested.top,
                SWP_NOZORDER,
            );
            let _ = InvalidateRect(hwnd, None, false);
            LRESULT(0)
        }
        WM_NCHITTEST => LRESULT(HTCLIENT as isize),
        WM_MOUSEMOVE => {
            let x = (lp.0 & 0xffff) as i16 as f32;
            let y = ((lp.0 >> 16) & 0xffff) as i16 as f32;
            let mut rc = RECT::default();
            let _ = GetClientRect(hwnd, &mut rc);
            let mut changed = false;
            APP.with(|cell| {
                if let Some(app) = cell.borrow_mut().as_mut() {
                    if !app.tracking_mouse {
                        let mut tme = TRACKMOUSEEVENT {
                            cbSize: std::mem::size_of::<TRACKMOUSEEVENT>() as u32,
                            dwFlags: TME_LEAVE,
                            hwndTrack: hwnd,
                            dwHoverTime: 0,
                        };
                        let _ = TrackMouseEvent(&mut tme);
                        app.tracking_mouse = true;
                    }
                    let scale = app.dpi as f32 / 96.0;
                    let w_dip = (rc.right - rc.left) as f32 / scale;
                    let hit = app.renderer.hit_test(&app.state, x / scale, y / scale, w_dip);
                    if hit != app.state.hover {
                        app.state.hover = hit;
                        changed = true;
                    }
                }
            });
            if changed {
                let _ = InvalidateRect(hwnd, None, false);
            }
            LRESULT(0)
        }
        WM_MOUSELEAVE => {
            let mut changed = false;
            APP.with(|cell| {
                if let Some(app) = cell.borrow_mut().as_mut() {
                    app.tracking_mouse = false;
                    if app.state.hover != Hit::None {
                        app.state.hover = Hit::None;
                        changed = true;
                    }
                }
            });
            if changed {
                let _ = InvalidateRect(hwnd, None, false);
            }
            LRESULT(0)
        }
        WM_LBUTTONDOWN => {
            let x = (lp.0 & 0xffff) as i16 as f32;
            let y = ((lp.0 >> 16) & 0xffff) as i16 as f32;
            let mut rc = RECT::default();
            let _ = GetClientRect(hwnd, &mut rc);
            let hit = APP.with(|cell| {
                let borrow = cell.borrow();
                let app = borrow.as_ref()?;
                let scale = app.dpi as f32 / 96.0;
                let w_dip = (rc.right - rc.left) as f32 / scale;
                Some(app.renderer.hit_test(&app.state, x / scale, y / scale, w_dip))
            });
            match hit.unwrap_or(Hit::None) {
                Hit::DragBar => {
                    let _ = ReleaseCapture();
                    let _ = SendMessageW(hwnd, WM_NCLBUTTONDOWN, WPARAM(HTCAPTION as usize), LPARAM(0));
                }
                Hit::Minimize => {
                    let _ = ShowWindow(hwnd, SW_MINIMIZE);
                }
                Hit::Close => {
                    let _ = ShowWindow(hwnd, SW_HIDE);
                }
                Hit::TabHome => set_tab(hwnd, Tab::Home),
                Hit::TabServers => set_tab(hwnd, Tab::Servers),
                Hit::TabSettings | Hit::GearShortcut => set_tab(hwnd, Tab::Settings),
                Hit::TabAbout => set_tab(hwnd, Tab::About),
                Hit::HeroChevron => {
                    APP.with(|cell| {
                        if let Some(app) = cell.borrow_mut().as_mut() {
                            app.state.mc_version = app.state.mc_version.toggle();
                        }
                    });
                    let _ = InvalidateRect(hwnd, None, false);
                }
                _ => {}
            }
            LRESULT(0)
        }
        WM_KEYDOWN => {
            let ctrl = (GetKeyState(VK_CONTROL.0 as i32) as u16 & 0x8000) != 0;
            if ctrl && wp.0 == b'W' as usize {
                let _ = DestroyWindow(hwnd);
                return LRESULT(0);
            }
            DefWindowProcW(hwnd, msg, wp, lp)
        }
        WM_TRAY_ICON => {
            let ev = (lp.0 & 0xffff) as u32;
            if ev == WM_RBUTTONUP {
                APP.with(|cell| {
                    if let Some(app) = cell.borrow().as_ref() {
                        if let Some(tray) = &app.tray {
                            tray.show_menu();
                        }
                    }
                });
            } else if ev == WM_LBUTTONDBLCLK {
                show_main(hwnd);
            }
            LRESULT(0)
        }
        WM_COMMAND => {
            dispatch_tray_cmd(hwnd, wp.0 & 0xffff);
            LRESULT(0)
        }
        WM_SETTINGCHANGE => {
            win::sync_menu_theme();
            DefWindowProcW(hwnd, msg, wp, lp)
        }
        WM_CLOSE => {
            let _ = ShowWindow(hwnd, SW_HIDE);
            LRESULT(0)
        }
        WM_DESTROY => {
            APP.with(|cell| {
                cell.borrow_mut().take();
            });
            PostQuitMessage(0);
            LRESULT(0)
        }
        _ => DefWindowProcW(hwnd, msg, wp, lp),
    }
}

fn main() {
    unsafe {
        let _ = SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        let _ = CoInitializeEx(None, COINIT_APARTMENTTHREADED);
    }

    let mutex_name = wide(version::SINGLE_INSTANCE_MUTEX);
    let _mutex = unsafe { CreateMutexW(None, false, PCWSTR(mutex_name.as_ptr())) };
    if unsafe { GetLastError() } == ERROR_ALREADY_EXISTS {
        let cls = wide(WINDOW_CLASS);
        let existing = unsafe { FindWindowW(PCWSTR(cls.as_ptr()), PCWSTR::null()) };
        if let Ok(hwnd) = existing {
            if !hwnd.0.is_null() {
                show_main(hwnd);
            }
        }
        unsafe { CoUninitialize() };
        return;
    }

    let _ = paths::ensure_data_layout();

    let hinst = unsafe { GetModuleHandleW(None).unwrap_or_default() };
    let cls = wide(WINDOW_CLASS);
    let title = wide(version::APP_NAME);
    let icon_big = unsafe {
        LoadImageW(hinst, PCWSTR(1 as *const u16), IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR)
            .map(|h| HICON(h.0))
            .unwrap_or_default()
    };
    let icon_small = unsafe {
        LoadImageW(hinst, PCWSTR(1 as *const u16), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR)
            .map(|h| HICON(h.0))
            .unwrap_or_default()
    };

    let wc = WNDCLASSEXW {
        cbSize: std::mem::size_of::<WNDCLASSEXW>() as u32,
        style: CS_HREDRAW | CS_VREDRAW,
        lpfnWndProc: Some(wnd_proc),
        hInstance: hinst.into(),
        hIcon: icon_big,
        hIconSm: icon_small,
        hCursor: unsafe { LoadCursorW(None, IDC_ARROW).unwrap_or_default() },
        lpszClassName: PCWSTR(cls.as_ptr()),
        ..Default::default()
    };
    unsafe { RegisterClassExW(&wc) };

    let hwnd = unsafe {
        CreateWindowExW(
            Default::default(),
            PCWSTR(cls.as_ptr()),
            PCWSTR(title.as_ptr()),
            WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU | WS_CLIPCHILDREN,
            CW_USEDEFAULT,
            CW_USEDEFAULT,
            BASE_WIDTH,
            BASE_HEIGHT,
            None,
            None,
            hinst,
            None,
        )
    }
    .expect("create window");

    let dpi = window_dpi(hwnd);
    let w = scale_i32(BASE_WIDTH, dpi);
    let h = scale_i32(BASE_HEIGHT, dpi);
    let screen_w = unsafe { windows::Win32::UI::WindowsAndMessaging::GetSystemMetrics(windows::Win32::UI::WindowsAndMessaging::SM_CXSCREEN) };
    let screen_h = unsafe { windows::Win32::UI::WindowsAndMessaging::GetSystemMetrics(windows::Win32::UI::WindowsAndMessaging::SM_CYSCREEN) };
    unsafe {
        let _ = SetWindowPos(hwnd, HWND::default(), (screen_w - w) / 2, (screen_h - h) / 2, w, h, SWP_NOZORDER);
    }

    let renderer = Renderer::new().expect("d2d renderer");
    let tray = Tray::new(hwnd);

    APP.with(|cell| {
        *cell.borrow_mut() = Some(App {
            dpi,
            state: UiState::default(),
            renderer,
            tray: Some(tray),
            tracking_mouse: false,
        });
    });

    unsafe {
        let _ = ShowWindow(hwnd, SW_SHOW);
        let _ = InvalidateRect(hwnd, None, false);
        let mut msg = MSG::default();
        while GetMessageW(&mut msg, None, 0, 0).as_bool() {
            let _ = TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        CoUninitialize();
    }
}