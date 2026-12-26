#![windows_subsystem = "windows"]

mod accounts;
mod config;
mod discord;
mod http;
mod icons;
mod jre;
mod minecraft;
mod mod_updater;
mod servers;
mod sha;
mod sysinfo;
mod tray;
mod ui;
mod updater;
mod win;

use std::fs;
use std::ptr;
use std::sync::atomic::{AtomicPtr, Ordering};
use std::sync::mpsc::{self, Receiver, Sender};

use com_shared::{paths, version};
use windows::core::PCWSTR;
use windows::Win32::Foundation::{
    GetLastError, ERROR_ALREADY_EXISTS, HWND, LPARAM, LRESULT, RECT, WPARAM,
};
use windows::Win32::Graphics::Dwm::{
    DwmSetWindowAttribute, DWMWA_USE_IMMERSIVE_DARK_MODE, DWMWA_WINDOW_CORNER_PREFERENCE,
    DWMWCP_ROUND,
};
use windows::Win32::Graphics::Gdi::{BeginPaint, EndPaint, InvalidateRect, PAINTSTRUCT};
use windows::Win32::System::Com::{CoInitializeEx, CoUninitialize, COINIT_APARTMENTTHREADED};
use windows::Win32::System::DataExchange::{
    CloseClipboard, EmptyClipboard, GetClipboardData, OpenClipboard, SetClipboardData,
};
use windows::Win32::System::LibraryLoader::GetModuleHandleW;
use windows::Win32::System::Memory::{GlobalAlloc, GlobalLock, GlobalUnlock, GMEM_MOVEABLE};
use windows::Win32::System::Threading::CreateMutexW;
use windows::Win32::UI::HiDpi::{
    SetProcessDpiAwarenessContext, DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2,
};
use windows::Win32::UI::Input::KeyboardAndMouse::{
    GetKeyState, ReleaseCapture, SetCapture, TrackMouseEvent, TME_LEAVE, TRACKMOUSEEVENT, VK_BACK,
    VK_CONTROL, VK_ESCAPE, VK_RETURN,
};
use windows::Win32::UI::Shell::ShellExecuteW;
use windows::Win32::UI::WindowsAndMessaging::{
    CreateWindowExW, DefWindowProcW, DestroyWindow, DispatchMessageW, FindWindowW, GetClientRect,
    GetMessageW, GetSystemMetrics, KillTimer, LoadCursorW, PostQuitMessage, RegisterClassExW,
    SendMessageW, SetForegroundWindow, SetTimer, SetWindowPos, SetWindowTextW, ShowWindow,
    TranslateMessage, CS_HREDRAW, CS_VREDRAW, CW_USEDEFAULT, HTCLIENT, HTCAPTION, IDC_ARROW, MSG,
    SM_CXICON, SM_CXSCREEN, SM_CXSMICON, SM_CYSCREEN, SWP_NOZORDER, SW_HIDE, SW_MINIMIZE,
    SW_RESTORE, SW_SHOW, WM_CHAR, WM_CLOSE, WM_COMMAND, WM_CREATE, WM_DESTROY, WM_DPICHANGED,
    WM_ERASEBKGND, WM_KEYDOWN, WM_LBUTTONDBLCLK, WM_LBUTTONDOWN, WM_LBUTTONUP, WM_MOUSEMOVE,
    WM_MOUSEWHEEL, WM_NCHITTEST, WM_NCLBUTTONDOWN, WM_PAINT, WM_RBUTTONUP, WM_SETTINGCHANGE,
    WM_SIZE, WM_TIMER, WNDCLASSEXW, WS_CLIPCHILDREN, WS_MINIMIZEBOX, WS_POPUP, WS_SYSMENU,
};

use accounts::{Account, AccountsStore};
use config::{load_servers, save_servers, ServerEntry, Settings};
use discord::DiscordRpc;
use icons::create_hicon_from_png;
use sysinfo::SysInfo;
use tray::{Tray, CMD_ABOUT, CMD_HOME, CMD_QUIT, CMD_SERVERS, CMD_SETTINGS, CMD_SHOW, WM_TRAY_ICON};
use ui::{HeroState, Hit, Renderer, SettingsSub, Tab, TextField, UiState, BASE_HEIGHT, BASE_WIDTH, RES_PRESETS};
use win::{scale_i32, wide, window_dpi};

const LOGO_BG_PNG: &[u8] = include_bytes!("../../../assets/logo-bg.png");
const WINDOW_CLASS: &str = "ComClientWindow";
const WM_MOUSELEAVE: u32 = 0x02A3;
const TIMER_TOAST: usize = 1;
const TIMER_EVENTS: usize = 2;
const CF_UNICODETEXT_ID: u32 = 13;

pub enum AppEvent {
    Status(String),
    Toast(String, String),
    MsDeviceCode { user_code: String, verification_uri: String, expires_in: u32 },
    MsSignedIn(Account),
    MsTokenRefreshed(Account),
    MsAuthError(String),
    AvatarReady { uuid: String, bgra: Vec<u8> },
    ServerPing { index: usize, online: Option<u32> },
    GameState { state: HeroState, message: String },
    UpdateStarting(String),
}

struct App {
    dpi: u32,
    state: UiState,
    renderer: Renderer,
    tray: Option<Tray>,
    discord: DiscordRpc,
    tx: Sender<AppEvent>,
    rx: Receiver<AppEvent>,
    tracking_mouse: bool,
}

static APP_PTR: AtomicPtr<App> = AtomicPtr::new(ptr::null_mut());

unsafe fn app_mut() -> Option<&'static mut App> {
    let p = APP_PTR.load(Ordering::Relaxed);
    if p.is_null() { None } else { Some(&mut *p) }
}

fn open_target(target: &str) {
    let op = wide("open");
    let t = wide(target);
    unsafe {
        ShellExecuteW(HWND::default(), PCWSTR(op.as_ptr()), PCWSTR(t.as_ptr()), None, None, SW_SHOW);
    }
}

fn copy_clipboard(hwnd: HWND, text: &str) {
    let w = wide(text);
    let byte_len = w.len() * 2;
    unsafe {
        if OpenClipboard(hwnd).is_err() {
            return;
        }
        let _ = EmptyClipboard();
        if let Ok(mem) = GlobalAlloc(GMEM_MOVEABLE, byte_len) {
            let p = GlobalLock(mem) as *mut u16;
            if !p.is_null() {
                ptr::copy_nonoverlapping(w.as_ptr(), p, w.len());
                let _ = GlobalUnlock(mem);
                let _ = SetClipboardData(CF_UNICODETEXT_ID, windows::Win32::Foundation::HANDLE(mem.0));
            }
        }
        let _ = CloseClipboard();
    }
}

fn read_clipboard(hwnd: HWND) -> String {
    unsafe {
        if OpenClipboard(hwnd).is_err() {
            return String::new();
        }
        let mut out = String::new();
        if let Ok(h) = GetClipboardData(CF_UNICODETEXT_ID) {
            let mem = windows::Win32::Foundation::HGLOBAL(h.0);
            let p = GlobalLock(mem) as *const u16;
            if !p.is_null() {
                let mut len = 0usize;
                while *p.add(len) != 0 && len < 1024 {
                    len += 1;
                }
                out = String::from_utf16_lossy(std::slice::from_raw_parts(p, len));
                let _ = GlobalUnlock(mem);
            }
        }
        let _ = CloseClipboard();
        out
    }
}

fn field_mut<'a>(app: &'a mut App, field: TextField) -> Option<&'a mut String> {
    match field {
        TextField::ServerAddr => Some(&mut app.state.server_input),
        TextField::JvmArgs => Some(&mut app.state.settings.jvm_args),
        TextField::PreLaunch => Some(&mut app.state.settings.pre_launch_cmd),
        TextField::Wrapper => Some(&mut app.state.settings.wrapper_cmd),
        TextField::PostExit => Some(&mut app.state.settings.post_exit_cmd),
        _ => None,
    }
}

fn apply_numeric_char(app: &mut App, field: TextField, ch: char, is_back: bool) {
    let cur = match field {
        TextField::RamMb => app.state.settings.ram_mb.to_string(),
        TextField::ResW => app.state.settings.res_width.to_string(),
        TextField::ResH => app.state.settings.res_height.to_string(),
        _ => return,
    };
    let mut s = cur;
    if is_back {
        s.pop();
    } else if ch.is_ascii_digit() && s.len() < 5 {
        s.push(ch);
    } else {
        return;
    }
    let val = s.parse::<u32>().unwrap_or(0);
    match field {
        TextField::RamMb => app.state.settings.ram_mb = val.min(app.state.max_ram_mb()),
        TextField::ResW => app.state.settings.res_width = val.min(7680),
        TextField::ResH => app.state.settings.res_height = val.min(4320),
        _ => {}
    }
    app.state.settings.save();
}

fn update_ram_from_x(app: &mut App, x_dip: f32, w_dip: f32) {
    let sr = app.renderer.slider_rect(w_dip, app.state.scroll_settings);
    let frac = ((x_dip - sr.left) / (sr.right - sr.left).max(1.0)).clamp(0.0, 1.0);
    let max_ram = app.state.max_ram_mb() as f32;
    let raw = 512.0 + frac * (max_ram - 512.0);
    let snapped = ((raw / 256.0).round() * 256.0).clamp(512.0, max_ram) as u32;
    app.state.settings.ram_mb = snapped;
    app.state.settings.save();
}

fn add_server_from_input(app: &mut App) {
    let addr = app.state.server_input.trim().to_string();
    if addr.is_empty() {
        app.state.push_toast("Enter a server address", "Example: play.example.net");
        return;
    }
    let name = addr.split(':').next().unwrap_or(&addr).to_string();
    app.state.servers.push(ServerEntry { name, address: addr, online: None });
    save_servers(&app.state.servers);
    app.state.server_input.clear();
    servers::spawn_ping_all(app.state.servers.clone(), app.state.settings.selected_version.clone(), app.tx.clone());
    app.state.push_toast("Server added", "Pinging server...");
}

fn start_launch(app: &mut App, server_addr: Option<String>) {
    match app.state.hero_state {
        HeroState::Launching => {
            app.state.push_toast("Already launching", "Please wait while Minecraft prepares");
            return;
        }
        HeroState::Running => {
            app.state.push_toast("Already running", "Close Minecraft before launching again");
            return;
        }
        HeroState::Idle | HeroState::Error | HeroState::Crashed => {}
    }
    let Some(acc) = app.state.accounts.active().cloned() else {
        app.state.ms_modal_open = true;
        app.state.ms_loading = true;
        app.state.ms_error.clear();
        app.state.ms_code.clear();
        accounts::spawn_device_code_login(app.tx.clone());
        return;
    };
    app.state.active_tab = Tab::Home;
    app.state.hero_state = HeroState::Launching;
    app.state.status_text = format!("Preparing {}...", app.state.settings.selected_version);
    minecraft::spawn_launch(
        app.state.settings.selected_version.clone(),
        app.state.settings.clone(),
        acc,
        server_addr,
        app.tx.clone(),
    );
}

fn show_main(hwnd: HWND) {
    unsafe {
        let _ = ShowWindow(hwnd, SW_SHOW);
        let _ = ShowWindow(hwnd, SW_RESTORE);
        let _ = SetForegroundWindow(hwnd);
    }
}

fn set_tab(hwnd: HWND, tab: Tab) {
    if let Some(app) = unsafe { app_mut() } {
        app.state.active_tab = tab;
        app.state.accounts_open = false;
        app.state.presets_open = false;
        app.state.focused_field = TextField::None;
        app.state.scroll_settings = 0.0;
        if tab == Tab::Servers && !app.state.servers.is_empty() {
            servers::spawn_ping_all(app.state.servers.clone(), app.state.settings.selected_version.clone(), app.tx.clone());
        }
    }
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

fn drain_events(hwnd: HWND) {
    let mut dirty = false;
    let mut close_for_update = false;
    if let Some(app) = unsafe { app_mut() } {
        while let Ok(ev) = app.rx.try_recv() {
            dirty = true;
            match ev {
                AppEvent::Status(s) => app.state.status_text = s,
                AppEvent::Toast(t, s) => app.state.push_toast(t, s),
                AppEvent::MsDeviceCode { user_code, verification_uri, expires_in } => {
                    app.state.ms_loading = false;
                    app.state.ms_code = user_code;
                    app.state.ms_uri = verification_uri;
                    app.state.ms_expires_left = expires_in;
                    app.state.ms_error.clear();
                }
                AppEvent::MsSignedIn(acc) => {
                    let uuid = acc.uuid.clone();
                    if let Some(existing) = app.state.accounts.accounts.iter().position(|a| a.uuid == acc.uuid) {
                        app.state.accounts.accounts[existing] = acc;
                        app.state.accounts.selected = Some(existing);
                    } else {
                        app.state.accounts.accounts.push(acc);
                        app.state.accounts.selected = Some(app.state.accounts.accounts.len() - 1);
                    }
                    app.state.accounts.save();
                    accounts::spawn_avatar_fetch(uuid, app.tx.clone());
                    app.state.ms_modal_open = false;
                    app.state.ms_loading = false;
                    app.state.push_toast("Successfully logged in!", "Ready to launch Com Client");
                }
                AppEvent::MsTokenRefreshed(acc) => {
                    if let Some(existing) = app.state.accounts.accounts.iter().position(|a| a.uuid == acc.uuid) {
                        app.state.accounts.accounts[existing] = acc;
                        app.state.accounts.save();
                    }
                }
                AppEvent::AvatarReady { uuid, bgra } => {
                    app.renderer.set_avatar(&uuid, &bgra);
                    app.state.avatars.insert(uuid, bgra);
                }
                AppEvent::MsAuthError(err) => {
                    app.state.ms_loading = false;
                    app.state.ms_error = err;
                }
                AppEvent::ServerPing { index, online } => {
                    if let Some(s) = app.state.servers.get_mut(index) {
                        s.online = online;
                    }
                }
                AppEvent::GameState { state, message } => {
                    let was_running = app.state.hero_state == HeroState::Running;
                    app.state.hero_state = state;
                    app.state.status_text = message;
                    if state == HeroState::Running {
                        app.discord.update("Playing Minecraft", &format!("Com {}", app.state.settings.selected_version));
                        match app.state.settings.on_game_launch {
                            1 => unsafe { let _ = ShowWindow(hwnd, SW_MINIMIZE); },
                            2 => unsafe { let _ = ShowWindow(hwnd, SW_HIDE); },
                            _ => {}
                        }
                    } else {
                        app.discord.update("In Com Launcher", &format!("Version {}", app.state.settings.selected_version));
                        if was_running {
                            match app.state.settings.on_game_close {
                                1 => show_main(hwnd),
                                2 if state == HeroState::Idle => unsafe { let _ = DestroyWindow(hwnd); },
                                _ => {}
                            }
                        }
                    }
                }
                AppEvent::UpdateStarting(_) => {
                    close_for_update = true;
                }
            }
        }
    }
    if dirty {
        unsafe { let _ = InvalidateRect(hwnd, None, false); }
    }
    if close_for_update {
        unsafe { let _ = DestroyWindow(hwnd); }
    }
}

fn handle_click(hwnd: HWND, hit: Hit, x_dip: f32, w_dip: f32) {
    let Some(app) = (unsafe { app_mut() }) else {
        return;
    };
    app.state.focused_field = TextField::None;

    if hit != Hit::SetPresetsBtn {
        app.state.presets_open = false;
    }

    match hit {
        Hit::DragBar => unsafe {
            let _ = ReleaseCapture();
            let _ = SendMessageW(hwnd, WM_NCLBUTTONDOWN, WPARAM(HTCAPTION as usize), LPARAM(0));
            return;
        },
        Hit::Minimize => unsafe { let _ = ShowWindow(hwnd, SW_MINIMIZE); return; },
        Hit::Close => unsafe { let _ = DestroyWindow(hwnd); return; },
        Hit::Accounts => {
            app.state.accounts_open = !app.state.accounts_open;
        }
        Hit::AccountsSelect(i) => {
            if i < app.state.accounts.accounts.len() {
                app.state.accounts.selected = Some(i);
                app.state.accounts.save();
            }
            app.state.accounts_open = false;
        }
        Hit::AccountsRemove(i) => {
            if i < app.state.accounts.accounts.len() {
                if matches!(app.state.remove_account_confirm, Some((idx, _)) if idx == i) {
                    let removed = app.state.accounts.accounts.remove(i);
                    app.state.avatars.remove(&removed.uuid);
                    app.state.remove_account_confirm = None;
                    app.state.accounts.selected = if app.state.accounts.accounts.is_empty() { None } else { Some(0) };
                    app.state.accounts.save();
                } else {
                    app.state.remove_account_confirm = Some((i, 3));
                }
            }
        }
        Hit::AccountsAddMs => {
            app.state.accounts_open = false;
            app.state.ms_modal_open = true;
            app.state.ms_loading = true;
            app.state.ms_error.clear();
            app.state.ms_code.clear();
            app.state.ms_expires_left = 900;
            accounts::spawn_device_code_login(app.tx.clone());
        }
        Hit::ModalClose => {
            app.state.accounts_open = false;
            app.state.ms_modal_open = false;
        }
        Hit::ModalCopyCode => {
            if !app.state.ms_code.is_empty() {
                copy_clipboard(hwnd, &app.state.ms_code);
                app.state.push_toast("Code copied", app.state.ms_code.clone());
            }
        }
        Hit::ModalRetry => {
            app.state.ms_loading = true;
            app.state.ms_error.clear();
            app.state.ms_code.clear();
            app.state.ms_expires_left = 900;
            accounts::spawn_device_code_login(app.tx.clone());
        }
        Hit::ModalOpenLink => {
            open_target(&app.state.ms_uri);
        }
        Hit::TabHome => set_tab(hwnd, Tab::Home),
        Hit::TabServers => set_tab(hwnd, Tab::Servers),
        Hit::TabSettings => set_tab(hwnd, Tab::Settings),
        Hit::TabAbout => set_tab(hwnd, Tab::About),
        Hit::GearShortcut => {
            app.state.active_tab = Tab::Settings;
            app.state.settings_sub = SettingsSub::Game;
            app.state.scroll_settings = 0.0;
        }
        Hit::HeroMain => {
            start_launch(app, None);
        }
        Hit::HeroChevron => {
            if matches!(app.state.hero_state, HeroState::Idle | HeroState::Error | HeroState::Crashed) {
                app.state.toggle_version();
                if matches!(app.state.hero_state, HeroState::Error | HeroState::Crashed) {
                    app.state.hero_state = HeroState::Idle;
                    app.state.status_text = "Launch game to view details.".to_string();
                }
                app.discord.update("In Com Launcher", &format!("Version {}", app.state.settings.selected_version));
            }
        }
        Hit::SrvInput => {
            app.state.focused_field = TextField::ServerAddr;
        }
        Hit::SrvAdd => {
            add_server_from_input(app);
        }
        Hit::SrvSync => {
            match servers::write_servers_dat(&app.state.servers) {
                Ok(_) => app.state.push_toast("Synced", "Updated game\\servers.dat"),
                Err(e) => app.state.push_toast("Sync failed", e.to_string()),
            }
        }
        Hit::SrvRefresh => {
            servers::spawn_ping_all(app.state.servers.clone(), app.state.settings.selected_version.clone(), app.tx.clone());
            app.state.push_toast("Refreshing", "Pinging saved servers...");
        }
        Hit::SrvPlay(i) => {
            if let Some(s) = app.state.servers.get(i) {
                let addr = s.address.clone();
                start_launch(app, Some(addr));
            }
        }
        Hit::SrvDelete(i) => {
            if i < app.state.servers.len() {
                app.state.servers.remove(i);
                save_servers(&app.state.servers);
                app.state.push_toast("Server removed", "Updated config\\servers.json");
            }
        }
        Hit::SetAdvanced => {
            app.state.settings.show_advanced = !app.state.settings.show_advanced;
            app.state.scroll_settings = app.state.scroll_settings.min(app.state.max_scroll_settings());
            app.state.settings.save();
        }
        Hit::SetSubGame => {
            app.state.settings_sub = SettingsSub::Game;
            app.state.scroll_settings = 0.0;
        }
        Hit::SetSubLauncher => {
            app.state.settings_sub = SettingsSub::Launcher;
            app.state.scroll_settings = 0.0;
        }
        Hit::SetSubReset => {
            app.state.settings_sub = SettingsSub::Reset;
            app.state.scroll_settings = 0.0;
            app.state.confirm_reset_all = false;
            app.state.confirm_reset_game = false;
            app.state.confirm_reset_launcher = false;
        }
        Hit::SetPrealloc => { app.state.settings.preallocate = !app.state.settings.preallocate; app.state.settings.save(); }
        Hit::SetRamSlider => {
            app.state.ram_dragging = true;
            unsafe { SetCapture(hwnd) };
            update_ram_from_x(app, x_dip, w_dip);
        }
        Hit::SetRamBox => { app.state.focused_field = TextField::RamMb; }
        Hit::SetFullscreen => { app.state.settings.fullscreen = !app.state.settings.fullscreen; app.state.settings.save(); }
        Hit::SetResW => { app.state.focused_field = TextField::ResW; }
        Hit::SetResH => { app.state.focused_field = TextField::ResH; }
        Hit::SetPresetsBtn => { app.state.presets_open = !app.state.presets_open; }
        Hit::SetPresetItem(i) => {
            if let Some(&(rw, rh, _)) = RES_PRESETS.get(i) {
                app.state.settings.res_width = rw;
                app.state.settings.res_height = rh;
                app.state.settings.save();
            }
            app.state.presets_open = false;
        }
        Hit::SetIntelFlag => { app.state.settings.intel_perf_flag = !app.state.settings.intel_perf_flag; app.state.settings.save(); }
        Hit::SetJvmInput => { app.state.focused_field = TextField::JvmArgs; }
        Hit::SetGameErr => { app.state.settings.on_game_error = (app.state.settings.on_game_error + 1) % 2; app.state.settings.save(); }
        Hit::SetGameCrash => { app.state.settings.on_game_crash = (app.state.settings.on_game_crash + 1) % 3; app.state.settings.save(); }
        Hit::SetCmdPre => { app.state.focused_field = TextField::PreLaunch; }
        Hit::SetCmdWrap => { app.state.focused_field = TextField::Wrapper; }
        Hit::SetCmdPost => { app.state.focused_field = TextField::PostExit; }
        Hit::SetOnLaunch(v) => { app.state.settings.on_game_launch = v; app.state.settings.save(); }
        Hit::SetOnClose(v) => { app.state.settings.on_game_close = v; app.state.settings.save(); }
        Hit::SetDiscord(v) => {
            app.state.settings.discord_rpc = v;
            app.state.settings.save();
            app.discord.set_mode(v);
            if v == 0 {
                app.discord.update("In Com Launcher", &format!("Version {}", app.state.settings.selected_version));
            }
        }
        Hit::SetStartup(v) => { app.state.settings.on_system_startup = v; app.state.settings.save(); }
        Hit::SetDeepBehavior(v) => { app.state.settings.deep_link_behavior = v; app.state.settings.save(); }
        Hit::SetDeepVersion(v) => { app.state.settings.deep_link_version = v; app.state.settings.save(); }
        Hit::SetGameDirOpen => { let _ = fs::create_dir_all(&app.state.settings.game_dir); open_target(&app.state.settings.game_dir); }
        Hit::SetGameDirReset => { app.state.settings.game_dir = paths::game_dir().display().to_string(); app.state.settings.save(); }
        Hit::SetDownloadsDirOpen => { let _ = fs::create_dir_all(&app.state.settings.downloads_dir); open_target(&app.state.settings.downloads_dir); }
        Hit::SetDownloadsDirReset => { app.state.settings.downloads_dir = paths::downloads_dir().display().to_string(); app.state.settings.save(); }
        Hit::SetJreDirOpen => { let _ = fs::create_dir_all(&app.state.settings.jre_dir); open_target(&app.state.settings.jre_dir); }
        Hit::SetJreDirReset => { app.state.settings.jre_dir = paths::jre_dir().display().to_string(); app.state.settings.save(); }
        Hit::ResetCfg => { app.state.settings.reset_game(); app.state.push_toast("Config reset", "Game settings restored to default"); }
        Hit::ResetGameCfg => {
            let _ = fs::remove_file(paths::game_dir().join("options.txt"));
            app.state.push_toast("Game settings reset", "options.txt cleared");
        }
        Hit::ResetAssets => {
            let _ = fs::remove_dir_all(paths::assets_dir());
            let _ = paths::ensure_data_layout();
            app.state.push_toast("Assets cleared", "Will re-download on launch");
        }
        Hit::ResetDownloads => {
            let _ = fs::remove_dir_all(paths::downloads_dir());
            let _ = paths::ensure_data_layout();
            app.state.push_toast("Downloads cleared", "Temp download cache removed");
        }
        Hit::ResetJre => {
            let _ = fs::remove_dir_all(paths::jre_dir());
            let _ = paths::ensure_data_layout();
            app.state.push_toast("JRE cleared", "Java 8 will re-download on launch");
        }
        Hit::ResetLauncherCfg => { app.state.settings.reset_launcher(); app.state.push_toast("Launcher reset", "Launcher settings restored"); }
        Hit::ResetAll => {
            if !app.state.confirm_reset_all {
                app.state.confirm_reset_all = true;
            } else {
                app.state.confirm_reset_all = false;
                let _ = fs::remove_dir_all(paths::data_root());
                let _ = paths::ensure_data_layout();
                app.state.settings = Settings::default();
                app.state.settings.save();
                app.state.servers.clear();
                app.state.accounts = AccountsStore::default();
                app.state.push_toast("All data reset", "%APPDATA%\\Com-Client recreated");
            }
        }
        Hit::ResetGameDir => {
            if !app.state.confirm_reset_game {
                app.state.confirm_reset_game = true;
            } else {
                app.state.confirm_reset_game = false;
                let _ = fs::remove_dir_all(paths::game_dir());
                let _ = paths::ensure_data_layout();
                app.state.push_toast("Game directory reset", "Cleared %APPDATA%\\Com-Client\\game");
            }
        }
        Hit::ResetLauncherFull => {
            if !app.state.confirm_reset_launcher {
                app.state.confirm_reset_launcher = true;
            } else {
                app.state.confirm_reset_launcher = false;
                app.state.settings = Settings::default();
                app.state.settings.save();
                app.state.push_toast("Launcher reset", "Settings restored to default");
            }
        }
        Hit::AboutSupport | Hit::AboutDiscord => open_target(version::DISCORD_INVITE_URL),
        Hit::AboutDocs | Hit::AboutFaq | Hit::AboutGithub => open_target(version::REPO_URL),
        Hit::AboutLogsDir => {
            let d = paths::logs_dir();
            let _ = fs::create_dir_all(&d);
            open_target(&d.display().to_string());
        }
        Hit::AboutLogsLatest => {
            let p = paths::logs_dir().join("latest.log");
            if p.exists() {
                open_target(&p.display().to_string());
            } else {
                app.state.push_toast("No logs yet", "Launch Minecraft to generate latest.log");
            }
        }
        Hit::ToastClose => { app.state.toast = None; }
        Hit::None => {}
    }

    unsafe { let _ = InvalidateRect(hwnd, None, false); }
}

unsafe extern "system" fn wnd_proc(hwnd: HWND, msg: u32, wp: WPARAM, lp: LPARAM) -> LRESULT {
    if let Some(app) = app_mut() {
        if let Some(tray) = app.tray.as_mut() {
            if tray.taskbar_created_msg() != 0 && msg == tray.taskbar_created_msg() {
                tray.restore();
                return LRESULT(0);
            }
        }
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
            let _ = SetTimer(hwnd, TIMER_TOAST, 1000, None);
            let _ = SetTimer(hwnd, TIMER_EVENTS, 100, None);
            LRESULT(0)
        }
        WM_TIMER => {
            if wp.0 == TIMER_TOAST {
                if let Some(app) = app_mut() {
                    let mut redraw = false;
                    if let Some(t) = app.state.toast.as_mut() {
                        if t.ticks_left <= 1 {
                            app.state.toast = None;
                        } else {
                            t.ticks_left -= 1;
                        }
                        redraw = true;
                    }
                    if app.state.ms_modal_open && app.state.ms_expires_left > 0 {
                        app.state.ms_expires_left -= 1;
                        redraw = true;
                    }
                    if let Some((_, secs)) = app.state.remove_account_confirm.as_mut() {
                        if *secs <= 1 {
                            app.state.remove_account_confirm = None;
                        } else {
                            *secs -= 1;
                        }
                        redraw = true;
                    }
                    if redraw {
                        let _ = InvalidateRect(hwnd, None, false);
                    }
                }
            } else if wp.0 == TIMER_EVENTS {
                drain_events(hwnd);
            }
            LRESULT(0)
        }
        WM_ERASEBKGND => LRESULT(1),
        WM_PAINT => {
            let mut ps = PAINTSTRUCT::default();
            let _ = BeginPaint(hwnd, &mut ps);
            if let Some(app) = app_mut() {
                app.renderer.draw(hwnd, app.dpi, &app.state);
            }
            let _ = EndPaint(hwnd, &ps);
            LRESULT(0)
        }
        WM_SIZE => {
            let w = (lp.0 & 0xffff) as u32;
            let h = ((lp.0 >> 16) & 0xffff) as u32;
            if let Some(app) = app_mut() {
                app.renderer.resize(w, h, app.dpi);
            }
            let _ = InvalidateRect(hwnd, None, false);
            LRESULT(0)
        }
        WM_DPICHANGED => {
            let new_dpi = (wp.0 & 0xffff) as u32;
            let suggested = &*(lp.0 as *const RECT);
            if let Some(app) = app_mut() {
                app.dpi = new_dpi.max(96);
                app.renderer.resize(
                    (suggested.right - suggested.left).max(1) as u32,
                    (suggested.bottom - suggested.top).max(1) as u32,
                    app.dpi,
                );
            }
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
            if let Some(app) = app_mut() {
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
                let h_dip = (rc.bottom - rc.top) as f32 / scale;
                if app.state.ram_dragging {
                    update_ram_from_x(app, x / scale, w_dip);
                    let _ = InvalidateRect(hwnd, None, false);
                } else {
                    let hit = app.renderer.hit_test(&app.state, x / scale, y / scale, w_dip, h_dip);
                    if hit != app.state.hover {
                        app.state.hover = hit;
                        if hit != Hit::HeroMain {
                            app.state.hero_pressed = false;
                        }
                        let _ = InvalidateRect(hwnd, None, false);
                    }
                }
            }
            LRESULT(0)
        }
        WM_MOUSELEAVE => {
            if let Some(app) = app_mut() {
                app.tracking_mouse = false;
                if app.state.hover != Hit::None || app.state.hero_pressed {
                    app.state.hover = Hit::None;
                    app.state.hero_pressed = false;
                    let _ = InvalidateRect(hwnd, None, false);
                }
            }
            LRESULT(0)
        }
        WM_LBUTTONDOWN => {
            let x = (lp.0 & 0xffff) as i16 as f32;
            let y = ((lp.0 >> 16) & 0xffff) as i16 as f32;
            let mut rc = RECT::default();
            let _ = GetClientRect(hwnd, &mut rc);
            if let Some(app) = app_mut() {
                let scale = app.dpi as f32 / 96.0;
                let w_dip = (rc.right - rc.left) as f32 / scale;
                let h_dip = (rc.bottom - rc.top) as f32 / scale;
                let hit = app.renderer.hit_test(&app.state, x / scale, y / scale, w_dip, h_dip);
                app.state.hero_pressed = hit == Hit::HeroMain;
                handle_click(hwnd, hit, x / scale, w_dip);
            }
            LRESULT(0)
        }
        WM_LBUTTONUP => {
            if let Some(app) = app_mut() {
                if app.state.ram_dragging {
                    app.state.ram_dragging = false;
                    let _ = ReleaseCapture();
                }
                if app.state.hero_pressed {
                    app.state.hero_pressed = false;
                    let _ = InvalidateRect(hwnd, None, false);
                }
            }
            LRESULT(0)
        }
        WM_MOUSEWHEEL => {
            let delta = ((wp.0 >> 16) as i16) as f32 / 120.0;
            if let Some(app) = app_mut() {
                if app.state.active_tab == Tab::Settings {
                    let max_s = app.state.max_scroll_settings();
                    app.state.scroll_settings = (app.state.scroll_settings - delta * 36.0).clamp(0.0, max_s);
                    let _ = InvalidateRect(hwnd, None, false);
                }
            }
            LRESULT(0)
        }
        WM_KEYDOWN => {
            let ctrl = (GetKeyState(VK_CONTROL.0 as i32) as u16 & 0x8000) != 0;
            if ctrl && wp.0 == b'W' as usize {
                let _ = DestroyWindow(hwnd);
                return LRESULT(0);
            }
            if wp.0 == VK_ESCAPE.0 as usize {
                if let Some(app) = app_mut() {
                    app.state.accounts_open = false;
                    app.state.ms_modal_open = false;
                    app.state.presets_open = false;
                    app.state.focused_field = TextField::None;
                    let _ = InvalidateRect(hwnd, None, false);
                }
                return LRESULT(0);
            }
            if ctrl && wp.0 == b'V' as usize {
                let pasted = read_clipboard(hwnd).replace(['\r', '\n'], "");
                if !pasted.is_empty() {
                    if let Some(app) = app_mut() {
                        let f = app.state.focused_field;
                        if let Some(buf) = field_mut(app, f) {
                            buf.push_str(&pasted);
                            app.state.settings.save();
                            let _ = InvalidateRect(hwnd, None, false);
                        }
                    }
                }
                return LRESULT(0);
            }
            if wp.0 == VK_RETURN.0 as usize {
                if let Some(app) = app_mut() {
                    if app.state.focused_field == TextField::ServerAddr {
                        add_server_from_input(app);
                        let _ = InvalidateRect(hwnd, None, false);
                    } else {
                        app.state.focused_field = TextField::None;
                        let _ = InvalidateRect(hwnd, None, false);
                    }
                }
                return LRESULT(0);
            }
            if wp.0 == VK_BACK.0 as usize {
                if let Some(app) = app_mut() {
                    let f = app.state.focused_field;
                    if matches!(f, TextField::RamMb | TextField::ResW | TextField::ResH) {
                        apply_numeric_char(app, f, '\0', true);
                        let _ = InvalidateRect(hwnd, None, false);
                    } else if let Some(buf) = field_mut(app, f) {
                        buf.pop();
                        app.state.settings.save();
                        let _ = InvalidateRect(hwnd, None, false);
                    }
                }
                return LRESULT(0);
            }
            DefWindowProcW(hwnd, msg, wp, lp)
        }
        WM_CHAR => {
            if let Some(ch) = char::from_u32(wp.0 as u32) {
                if !ch.is_control() {
                    if let Some(app) = app_mut() {
                        let f = app.state.focused_field;
                        if matches!(f, TextField::RamMb | TextField::ResW | TextField::ResH) {
                            apply_numeric_char(app, f, ch, false);
                            let _ = InvalidateRect(hwnd, None, false);
                        } else if let Some(buf) = field_mut(app, f) {
                            if buf.len() < 160 {
                                buf.push(ch);
                                if f != TextField::ServerAddr {
                                    app.state.settings.save();
                                }
                                let _ = InvalidateRect(hwnd, None, false);
                            }
                        }
                    }
                }
            }
            LRESULT(0)
        }
        WM_TRAY_ICON => {
            let ev = (lp.0 & 0xffff) as u32;
            if ev == WM_RBUTTONUP {
                if let Some(app) = app_mut() {
                    if let Some(tray) = &app.tray {
                        tray.show_menu();
                    }
                }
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
            let _ = DestroyWindow(hwnd);
            LRESULT(0)
        }
        WM_DESTROY => {
            let _ = KillTimer(hwnd, TIMER_TOAST);
            let _ = KillTimer(hwnd, TIMER_EVENTS);
            let p = APP_PTR.swap(ptr::null_mut(), Ordering::Relaxed);
            if !p.is_null() {
                drop(Box::from_raw(p));
            }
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
        if let Ok(hwnd) = unsafe { FindWindowW(PCWSTR(cls.as_ptr()), PCWSTR::null()) } {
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
    let icon_big_sz = unsafe { GetSystemMetrics(SM_CXICON) }.max(32) as u32;
    let icon_small_sz = unsafe { GetSystemMetrics(SM_CXSMICON) }.max(16) as u32;
    let icon_big = create_hicon_from_png(LOGO_BG_PNG, icon_big_sz);
    let icon_small = create_hicon_from_png(LOGO_BG_PNG, icon_small_sz);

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

    let _ = unsafe { SetWindowTextW(hwnd, PCWSTR(title.as_ptr())) };
    let dpi = window_dpi(hwnd);
    let w = scale_i32(BASE_WIDTH, dpi);
    let h = scale_i32(BASE_HEIGHT, dpi);
    let screen_w = unsafe { GetSystemMetrics(SM_CXSCREEN) };
    let screen_h = unsafe { GetSystemMetrics(SM_CYSCREEN) };
    unsafe {
        let _ = SetWindowPos(hwnd, HWND::default(), (screen_w - w) / 2, (screen_h - h) / 2, w, h, SWP_NOZORDER);
    }

    let settings = Settings::load();
    let servers_list = load_servers();
    let accounts_store = AccountsStore::load();
    let info = SysInfo::gather();
    let renderer = Renderer::new().expect("d2d renderer");
    let tray = Tray::new(hwnd);
    let (tx, rx) = mpsc::channel();
    let mut discord = DiscordRpc::new(settings.discord_rpc);
    discord.update("In Com Launcher", &format!("Version {}", settings.selected_version));

    if !servers_list.is_empty() {
        servers::spawn_ping_all(servers_list.clone(), settings.selected_version.clone(), tx.clone());
    }
    for acc in &accounts_store.accounts {
        accounts::spawn_avatar_fetch(acc.uuid.clone(), tx.clone());
    }
    updater::spawn_check(tx.clone());

    let app = Box::new(App {
        dpi,
        state: UiState::new(settings, servers_list, accounts_store, info),
        renderer,
        tray: Some(tray),
        discord,
        tx,
        rx,
        tracking_mouse: false,
    });
    APP_PTR.store(Box::into_raw(app), Ordering::Relaxed);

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