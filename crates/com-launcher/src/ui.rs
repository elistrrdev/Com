use std::collections::HashMap;

use com_shared::{colors, image_scale, version};
use windows::core::{Interface, PCWSTR};
use windows::Win32::Foundation::{HWND, RECT};
use windows::Win32::Graphics::Direct2D::Common::{
    D2D1_ALPHA_MODE_PREMULTIPLIED, D2D1_COLOR_F, D2D1_GRADIENT_STOP, D2D1_PIXEL_FORMAT,
    D2D_POINT_2F, D2D_RECT_F, D2D_SIZE_U,
};
use windows::Win32::Graphics::Direct2D::{
    D2D1CreateFactory, ID2D1Bitmap, ID2D1Factory, ID2D1HwndRenderTarget, ID2D1SolidColorBrush,
    D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1_BITMAP_BRUSH_PROPERTIES,
    D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR, D2D1_BITMAP_PROPERTIES,
    D2D1_BRUSH_PROPERTIES, D2D1_DRAW_TEXT_OPTIONS_CLIP, D2D1_ELLIPSE, D2D1_EXTEND_MODE_CLAMP,
    D2D1_FACTORY_TYPE_SINGLE_THREADED, D2D1_HWND_RENDER_TARGET_PROPERTIES,
    D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES, D2D1_PRESENT_OPTIONS_NONE,
    D2D1_RENDER_TARGET_PROPERTIES, D2D1_ROUNDED_RECT, D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE,
};
use windows::Win32::Graphics::DirectWrite::{
    DWriteCreateFactory, IDWriteFactory, IDWriteFactory5, IDWriteFontCollection,
    IDWriteTextFormat, DWRITE_FACTORY_TYPE_SHARED, DWRITE_FONT_STRETCH_NORMAL,
    DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_WEIGHT_MEDIUM,
    DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_MEASURING_MODE_NATURAL,
    DWRITE_PARAGRAPH_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_NEAR,
    DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_TEXT_ALIGNMENT_TRAILING,
    DWRITE_WORD_WRAPPING_NO_WRAP,
};
use windows::Win32::Graphics::Dxgi::Common::DXGI_FORMAT_B8G8R8A8_UNORM;
use windows::Win32::UI::WindowsAndMessaging::GetClientRect;

use crate::accounts::AccountsStore;
use crate::config::{ServerEntry, Settings};
use crate::icons;
use crate::sysinfo::SysInfo;
use crate::win::wide;

const LOGO_PNG: &[u8] = include_bytes!("../../../assets/logo.png");
const LOGO_GREY_PNG: &[u8] = include_bytes!("../../../assets/logo-grey.png");
const WALLPAPER_PNG: &[u8] = include_bytes!("../../../assets/wallpaper/background.png");
const RELEASE_BANNER_PNG: &[u8] = include_bytes!("../../../assets/wallpaper/releases/v2026-12-25.png");
const FONT_BARLOW_REGULAR: &[u8] = include_bytes!("../../../assets/fonts/Barlow/Barlow-Regular.ttf");
const FONT_BARLOW_MEDIUM: &[u8] = include_bytes!("../../../assets/fonts/Barlow/Barlow-Medium.ttf");
const FONT_BARLOW_SEMIBOLD: &[u8] = include_bytes!("../../../assets/fonts/Barlow/Barlow-SemiBold.ttf");
const FONT_BARLOW_BOLD: &[u8] = include_bytes!("../../../assets/fonts/Barlow/Barlow-Bold.ttf");
const FONT_BARLOW_EXTRABOLD: &[u8] = include_bytes!("../../../assets/fonts/Barlow/Barlow-ExtraBold.ttf");

pub const BASE_WIDTH: i32 = 960;
pub const BASE_HEIGHT: i32 = 600;
const NAV_LOGO_DIP: f32 = 40.0;
const FOOTER_LOGO_DIP: f32 = 18.0;

#[derive(Clone, Copy, PartialEq, Eq)]
pub enum Tab {
    Home,
    Servers,
    Settings,
    About,
}

#[derive(Clone, Copy, PartialEq, Eq)]
pub enum SettingsSub {
    Game,
    Launcher,
    Reset,
}

#[derive(Clone, Copy, PartialEq, Eq)]
pub enum TextField {
    None,
    ServerAddr,
    RamMb,
    ResW,
    ResH,
    JvmArgs,
    PreLaunch,
    Wrapper,
    PostExit,
}

#[derive(Clone, Copy, PartialEq, Eq)]
pub enum HeroState {
    Idle,
    Launching,
    Running,
    Error,
    Crashed,
}

#[derive(Clone, Copy, PartialEq, Eq)]
pub enum Hit {
    None,
    DragBar,
    Accounts,
    AccountsSelect(usize),
    AccountsRemove(usize),
    AccountsAddMs,
    ModalClose,
    ModalCopyCode,
    ModalRetry,
    ModalOpenLink,
    TabHome,
    TabServers,
    TabSettings,
    TabAbout,
    Minimize,
    Close,
    HeroMain,
    HeroChevron,
    GearShortcut,
    SrvSync,
    SrvInput,
    SrvAdd,
    SrvRefresh,
    SrvPlay(usize),
    SrvDelete(usize),
    SetAdvanced,
    SetSubGame,
    SetSubLauncher,
    SetSubReset,
    SetPrealloc,
    SetRamSlider,
    SetRamBox,
    SetFullscreen,
    SetResW,
    SetResH,
    SetPresetsBtn,
    SetPresetItem(usize),
    SetIntelFlag,
    SetJvmInput,
    SetGameErr,
    SetGameCrash,
    SetCmdPre,
    SetCmdWrap,
    SetCmdPost,
    SetOnLaunch(u8),
    SetOnClose(u8),
    SetDiscord(u8),
    SetGameDirOpen,
    SetGameDirReset,
    SetDownloadsDirOpen,
    SetDownloadsDirReset,
    SetStartup(u8),
    SetDeepBehavior(u8),
    SetDeepVersion(u8),
    SetJreDirOpen,
    SetJreDirReset,
    ResetCfg,
    ResetGameCfg,
    ResetAssets,
    ResetDownloads,
    ResetJre,
    ResetLauncherCfg,
    ResetAll,
    ResetGameDir,
    ResetLauncherFull,
    AboutSupport,
    AboutDocs,
    AboutFaq,
    AboutLogsDir,
    AboutLogsLatest,
    AboutDiscord,
    AboutGithub,
    ToastClose,
}

pub struct Toast {
    pub title: String,
    pub subtitle: String,
    pub ticks_left: u32,
}

pub struct UiState {
    pub active_tab: Tab,
    pub settings_sub: SettingsSub,
    pub hover: Hit,
    pub settings: Settings,
    pub servers: Vec<ServerEntry>,
    pub accounts: AccountsStore,
    pub sysinfo: SysInfo,
    pub status_text: String,
    pub hero_state: HeroState,
    pub hero_pressed: bool,
    pub server_input: String,
    pub focused_field: TextField,
    pub accounts_open: bool,
    pub remove_account_confirm: Option<(usize, u8)>,
    pub avatars: HashMap<String, Vec<u8>>,
    pub ms_modal_open: bool,
    pub ms_loading: bool,
    pub ms_code: String,
    pub ms_uri: String,
    pub ms_expires_left: u32,
    pub ms_error: String,
    pub presets_open: bool,
    pub scroll_settings: f32,
    pub ram_dragging: bool,
    pub confirm_reset_all: bool,
    pub confirm_reset_game: bool,
    pub confirm_reset_launcher: bool,
    pub toast: Option<Toast>,
}

impl UiState {
    pub fn new(settings: Settings, servers: Vec<ServerEntry>, accounts: AccountsStore, sysinfo: SysInfo) -> Self {
        Self {
            active_tab: Tab::Home,
            settings_sub: SettingsSub::Game,
            hover: Hit::None,
            settings,
            servers,
            accounts,
            sysinfo,
            status_text: "Launch game to view details.".to_string(),
            hero_state: HeroState::Idle,
            hero_pressed: false,
            server_input: String::new(),
            focused_field: TextField::None,
            accounts_open: false,
            remove_account_confirm: None,
            avatars: HashMap::new(),
            ms_modal_open: false,
            ms_loading: false,
            ms_code: String::new(),
            ms_uri: "https://www.microsoft.com/link".to_string(),
            ms_expires_left: 0,
            ms_error: String::new(),
            presets_open: false,
            scroll_settings: 0.0,
            ram_dragging: false,
            confirm_reset_all: false,
            confirm_reset_game: false,
            confirm_reset_launcher: false,
            toast: None,
        }
    }

    pub fn push_toast(&mut self, title: impl Into<String>, subtitle: impl Into<String>) {
        self.toast = Some(Toast {
            title: title.into(),
            subtitle: subtitle.into(),
            ticks_left: 5,
        });
    }

    pub fn toggle_version(&mut self) {
        if self.settings.selected_version == "1.8.9" {
            self.settings.selected_version = "1.7.10".to_string();
        } else {
            self.settings.selected_version = "1.8.9".to_string();
        }
        self.settings.save();
    }

    pub fn max_ram_mb(&self) -> u32 {
        ((self.sysinfo.ram_gb.max(2) as u32) * 1024).clamp(2048, 32768)
    }

    pub fn max_scroll_settings(&self) -> f32 {
        if !self.settings.show_advanced {
            return 0.0;
        }
        match self.settings_sub {
            SettingsSub::Game => 64.0,
            SettingsSub::Launcher => 168.0,
            SettingsSub::Reset => 0.0,
        }
    }
}

pub const RES_PRESETS: &[(u32, u32, &str)] = &[
    (854, 480, "854 x 480"),
    (1280, 720, "1280 x 720"),
    (1600, 900, "1600 x 900"),
    (1920, 1080, "1920 x 1080"),
    (2560, 1440, "2560 x 1440"),
];

pub struct Renderer {
    d2d: ID2D1Factory,
    dwrite: IDWriteFactory,
    rt: Option<ID2D1HwndRenderTarget>,
    logo_src: Option<image_scale::RgbaImage>,
    logo_grey_src: Option<image_scale::RgbaImage>,
    wall_src: Option<image_scale::RgbaImage>,
    banner_src: Option<image_scale::RgbaImage>,
    logo_bmp: Option<ID2D1Bitmap>,
    logo_grey_bmp: Option<ID2D1Bitmap>,
    wall_bmp: Option<ID2D1Bitmap>,
    banner_bmp: Option<ID2D1Bitmap>,
    avatar_bmps: HashMap<String, ID2D1Bitmap>,
    bmp_dpi: u32,
    fmt_nav: IDWriteTextFormat,
    fmt_btn: IDWriteTextFormat,
    fmt_btn_left: IDWriteTextFormat,
    fmt_hero: IDWriteTextFormat,
    fmt_title: IDWriteTextFormat,
    fmt_section: IDWriteTextFormat,
    fmt_body: IDWriteTextFormat,
    fmt_body_bold: IDWriteTextFormat,
    fmt_body_center: IDWriteTextFormat,
    fmt_small: IDWriteTextFormat,
    fmt_small_right: IDWriteTextFormat,
    fmt_small_center: IDWriteTextFormat,
    fmt_tooltip: IDWriteTextFormat,
    fmt_code: IDWriteTextFormat,
}

fn color(hex: u32, a: f32) -> D2D1_COLOR_F {
    let (r, g, b) = colors::rgb_bytes(hex);
    D2D1_COLOR_F {
        r: r as f32 / 255.0,
        g: g as f32 / 255.0,
        b: b as f32 / 255.0,
        a,
    }
}

fn rect(x: f32, y: f32, w: f32, h: f32) -> D2D_RECT_F {
    D2D_RECT_F { left: x, top: y, right: x + w, bottom: y + h }
}

fn rrect(x: f32, y: f32, w: f32, h: f32, r: f32) -> D2D1_ROUNDED_RECT {
    D2D1_ROUNDED_RECT {
        rect: D2D_RECT_F { left: x + 0.5, top: y + 0.5, right: x + w - 0.5, bottom: y + h - 0.5 },
        radiusX: r,
        radiusY: r,
    }
}

fn inside(x: f32, y: f32, r: D2D_RECT_F) -> bool {
    x >= r.left && x <= r.right && y >= r.top && y <= r.bottom
}

fn build_barlow_collection(dwrite: &IDWriteFactory) -> Option<IDWriteFontCollection> {
    let f5: IDWriteFactory5 = dwrite.cast().ok()?;
    let loader = unsafe { f5.CreateInMemoryFontFileLoader().ok()? };
    unsafe { f5.RegisterFontFileLoader(&loader).ok()? };
    let builder = unsafe { f5.CreateFontSetBuilder().ok()? };
    for data in [FONT_BARLOW_REGULAR, FONT_BARLOW_MEDIUM, FONT_BARLOW_SEMIBOLD, FONT_BARLOW_BOLD, FONT_BARLOW_EXTRABOLD] {
        if let Ok(ff) = unsafe { loader.CreateInMemoryFontFileReference(dwrite, data.as_ptr() as *const _, data.len() as u32, None) } {
            let _ = unsafe { builder.AddFontFile(&ff) };
        }
    }
    let font_set = unsafe { builder.CreateFontSet().ok()? };
    let col1 = unsafe { f5.CreateFontCollectionFromFontSet(&font_set).ok()? };
    col1.cast().ok()
}

fn make_format(
    dw: &IDWriteFactory,
    collection: Option<&IDWriteFontCollection>,
    family: &str,
    size: f32,
    weight: windows::Win32::Graphics::DirectWrite::DWRITE_FONT_WEIGHT,
    halign: windows::Win32::Graphics::DirectWrite::DWRITE_TEXT_ALIGNMENT,
    valign: windows::Win32::Graphics::DirectWrite::DWRITE_PARAGRAPH_ALIGNMENT,
    nowrap: bool,
) -> IDWriteTextFormat {
    let fam = wide(family);
    let loc = wide("en-us");
    let fmt = unsafe {
        dw.CreateTextFormat(
            PCWSTR(fam.as_ptr()),
            collection,
            weight,
            DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL,
            size,
            PCWSTR(loc.as_ptr()),
        )
    }
    .expect("dwrite format");
    unsafe {
        let _ = fmt.SetTextAlignment(halign);
        let _ = fmt.SetParagraphAlignment(valign);
        if nowrap {
            let _ = fmt.SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        }
    }
    fmt
}

impl Renderer {
    pub fn new() -> windows::core::Result<Self> {
        let d2d: ID2D1Factory = unsafe { D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, None)? };
        let dwrite: IDWriteFactory = unsafe { DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED)? };
        let col = build_barlow_collection(&dwrite);
        let fam = if col.is_some() { "Barlow" } else { "Segoe UI" };
        let c = col.as_ref();
        Ok(Self {
            fmt_nav: make_format(&dwrite, c, fam, 13.0, DWRITE_FONT_WEIGHT_BOLD, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, true),
            fmt_btn: make_format(&dwrite, c, fam, 13.0, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, true),
            fmt_btn_left: make_format(&dwrite, c, fam, 13.0, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, true),
            fmt_hero: make_format(&dwrite, c, fam, 22.0, windows::Win32::Graphics::DirectWrite::DWRITE_FONT_WEIGHT(800), DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, true),
            fmt_title: make_format(&dwrite, c, fam, 27.0, DWRITE_FONT_WEIGHT_BOLD, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, true),
            fmt_section: make_format(&dwrite, c, fam, 14.5, DWRITE_FONT_WEIGHT_BOLD, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, true),
            fmt_body: make_format(&dwrite, c, fam, 13.0, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, false),
            fmt_body_bold: make_format(&dwrite, c, fam, 14.0, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, true),
            fmt_body_center: make_format(&dwrite, c, fam, 13.0, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false),
            fmt_small: make_format(&dwrite, c, fam, 12.0, DWRITE_FONT_WEIGHT_MEDIUM, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, true),
            fmt_small_right: make_format(&dwrite, c, fam, 12.0, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, true),
            fmt_small_center: make_format(&dwrite, c, fam, 11.5, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, true),
            fmt_tooltip: make_format(&dwrite, c, fam, 12.0, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, true),
            fmt_code: make_format(&dwrite, c, fam, 21.0, windows::Win32::Graphics::DirectWrite::DWRITE_FONT_WEIGHT(800), DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, true),
            logo_src: image_scale::decode_png(LOGO_PNG),
            logo_grey_src: image_scale::decode_png(LOGO_GREY_PNG),
            wall_src: image_scale::decode_png(WALLPAPER_PNG),
            banner_src: image_scale::decode_png(RELEASE_BANNER_PNG),
            logo_bmp: None,
            logo_grey_bmp: None,
            wall_bmp: None,
            banner_bmp: None,
            avatar_bmps: HashMap::new(),
            bmp_dpi: 0,
            rt: None,
            d2d,
            dwrite,
        })
    }

    fn ms_code_group(&self, mx: f32, code: &str) -> (f32, f32, f32) {
        let mut code_w = code.len() as f32 * 13.0;
        let wt: Vec<u16> = code.encode_utf16().collect();
        if let Ok(layout) = unsafe { self.dwrite.CreateTextLayout(&wt, &self.fmt_code, 300.0, 40.0) } {
            let mut m = windows::Win32::Graphics::DirectWrite::DWRITE_TEXT_METRICS::default();
            if unsafe { layout.GetMetrics(&mut m) }.is_ok() {
                code_w = m.width;
            }
        }
        let gap = 10.0;
        let icon_w = 12.0;
        let start_x = mx + (360.0 - (code_w + gap + icon_w)) * 0.5;
        (start_x, code_w, start_x + code_w + gap)
    }

    pub fn discard(&mut self) {
        self.logo_bmp = None;
        self.logo_grey_bmp = None;
        self.wall_bmp = None;
        self.banner_bmp = None;
        self.avatar_bmps.clear();
        self.bmp_dpi = 0;
        self.rt = None;
    }

    pub fn set_avatar(&mut self, uuid: &str, bgra: &[u8]) {
        if bgra.len() != 8 * 8 * 4 {
            return;
        }
        let Some(rt) = &self.rt else { return };
        let props = D2D1_BITMAP_PROPERTIES {
            pixelFormat: D2D1_PIXEL_FORMAT {
                format: DXGI_FORMAT_B8G8R8A8_UNORM,
                alphaMode: D2D1_ALPHA_MODE_PREMULTIPLIED,
            },
            dpiX: 96.0,
            dpiY: 96.0,
        };
        if let Ok(bmp) = unsafe { rt.CreateBitmap(D2D_SIZE_U { width: 8, height: 8 }, Some(bgra.as_ptr() as *const _), 8 * 4, &props) } {
            self.avatar_bmps.insert(uuid.to_string(), bmp);
        }
    }

    fn rebuild_bitmaps(&mut self, dpi: u32) {
        let Some(rt) = &self.rt else { return };
        let scale = dpi as f32 / 96.0;
        let nav_px = (NAV_LOGO_DIP * scale).round().max(16.0) as u32;
        let foot_px = (FOOTER_LOGO_DIP * scale).round().max(12.0) as u32;
        let props = D2D1_BITMAP_PROPERTIES {
            pixelFormat: D2D1_PIXEL_FORMAT {
                format: DXGI_FORMAT_B8G8R8A8_UNORM,
                alphaMode: D2D1_ALPHA_MODE_PREMULTIPLIED,
            },
            dpiX: dpi as f32,
            dpiY: dpi as f32,
        };
        if let Some(src) = &self.logo_src {
            let bgra = image_scale::downsample_to_bgra_premul(src, nav_px, nav_px);
            self.logo_bmp = unsafe {
                rt.CreateBitmap(D2D_SIZE_U { width: nav_px, height: nav_px }, Some(bgra.as_ptr() as *const _), nav_px * 4, &props).ok()
            };
        }
        if let Some(src) = &self.logo_grey_src {
            let bgra = image_scale::downsample_to_bgra_premul(src, foot_px, foot_px);
            self.logo_grey_bmp = unsafe {
                rt.CreateBitmap(D2D_SIZE_U { width: foot_px, height: foot_px }, Some(bgra.as_ptr() as *const _), foot_px * 4, &props).ok()
            };
        }
        if let Some(src) = &self.wall_src {
            let ww = (BASE_WIDTH as f32 * scale).round().max(64.0) as u32;
            let wh = ((ww as f32) * (src.height as f32 / src.width.max(1) as f32)).round().max(32.0) as u32;
            let bgra = image_scale::downsample_to_bgra_premul(src, ww, wh);
            self.wall_bmp = unsafe {
                rt.CreateBitmap(D2D_SIZE_U { width: ww, height: wh }, Some(bgra.as_ptr() as *const _), ww * 4, &props).ok()
            };
        }
        if let Some(src) = &self.banner_src {
            let bw = ((BASE_WIDTH as f32 - 40.0) * scale).round().max(64.0) as u32;
            let bh = ((bw as f32) * (src.height as f32 / src.width.max(1) as f32)).round().max(32.0) as u32;
            let bgra = image_scale::downsample_to_bgra_premul(src, bw, bh);
            self.banner_bmp = unsafe {
                rt.CreateBitmap(D2D_SIZE_U { width: bw, height: bh }, Some(bgra.as_ptr() as *const _), bw * 4, &props).ok()
            };
        }
        self.bmp_dpi = dpi;
    }

    fn ensure_target(&mut self, hwnd: HWND, dpi: u32) -> windows::core::Result<ID2D1HwndRenderTarget> {
        if self.rt.is_none() {
            let mut rc = RECT::default();
            unsafe { GetClientRect(hwnd, &mut rc)? };
            let props = D2D1_RENDER_TARGET_PROPERTIES::default();
            let hwnd_props = D2D1_HWND_RENDER_TARGET_PROPERTIES {
                hwnd,
                pixelSize: D2D_SIZE_U {
                    width: (rc.right - rc.left).max(1) as u32,
                    height: (rc.bottom - rc.top).max(1) as u32,
                },
                presentOptions: D2D1_PRESENT_OPTIONS_NONE,
            };
            let rt = unsafe { self.d2d.CreateHwndRenderTarget(&props, &hwnd_props)? };
            unsafe {
                rt.SetDpi(dpi as f32, dpi as f32);
                rt.SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
                rt.SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
            }
            self.rt = Some(rt);
        }
        if self.bmp_dpi != dpi || self.logo_bmp.is_none() {
            self.rebuild_bitmaps(dpi);
        }
        Ok(self.rt.as_ref().unwrap().clone())
    }

    pub fn resize(&mut self, w: u32, h: u32, dpi: u32) {
        if let Some(rt) = &self.rt {
            unsafe {
                let _ = rt.Resize(&D2D_SIZE_U { width: w.max(1), height: h.max(1) });
                rt.SetDpi(dpi as f32, dpi as f32);
            }
        }
        if self.bmp_dpi != dpi {
            self.rebuild_bitmaps(dpi);
        }
    }

    pub fn slider_rect(&self, w_dip: f32, scroll: f32) -> D2D_RECT_F {
        rect(320.0, 152.0 - scroll, w_dip - 420.0, 22.0)
    }

    pub fn hit_test(&self, state: &UiState, x: f32, y: f32, w: f32, h: f32) -> Hit {
        if let Some(_) = &state.toast {
            let tr = rect(w - 310.0, h - 108.0, 290.0, 56.0);
            if inside(x, y, rect(tr.right - 28.0, tr.top + 6.0, 22.0, 22.0)) {
                return Hit::ToastClose;
            }
        }

        if state.ms_modal_open {
            let mx = ((w - 360.0) * 0.5).round();
            let my = ((h - 410.0) * 0.5).round();
            if inside(x, y, rect(mx + 324.0, my + 12.0, 24.0, 24.0)) {
                return Hit::ModalClose;
            }
            if !state.ms_error.is_empty() {
                if inside(x, y, rect(mx + 120.0, my + 240.0, 120.0, 34.0)) {
                    return Hit::ModalRetry;
                }
            } else if !state.ms_code.is_empty() {
                let (_, _, copy_x) = self.ms_code_group(mx, &state.ms_code);
                if inside(x, y, rect(copy_x - 8.0, my + 240.0, 28.0, 32.0)) {
                    return Hit::ModalCopyCode;
                }
            }
            if inside(x, y, rect(mx + 50.0, my + 318.0, 260.0, 24.0)) {
                return Hit::ModalOpenLink;
            }
            if !inside(x, y, rect(mx, my, 360.0, 410.0)) {
                return Hit::ModalClose;
            }
            return Hit::None;
        }

        if state.accounts_open {
            let acc_count = state.accounts.accounts.len();
            let dh = 64.0 + acc_count as f32 * 40.0;
            let dr = rect(20.0, 62.0, 250.0, dh);
            for i in 0..acc_count {
                let ry = dr.top + 8.0 + i as f32 * 40.0;
                if inside(x, y, rect(dr.right - 34.0, ry + 6.0, 22.0, 22.0)) {
                    return Hit::AccountsRemove(i);
                }
                if inside(x, y, rect(dr.left + 8.0, ry, dr.right - dr.left - 16.0, 34.0)) {
                    return Hit::AccountsSelect(i);
                }
            }
            let add_y = dr.top + 8.0 + acc_count as f32 * 40.0;
            if inside(x, y, rect(dr.left + 8.0, add_y, dr.right - dr.left - 16.0, 46.0)) {
                return Hit::AccountsAddMs;
            }
            if !inside(x, y, rect(20.0, 18.0, 152.0, 36.0)) && !inside(x, y, dr) {
                return Hit::ModalClose;
            }
        }

        if state.presets_open && state.active_tab == Tab::Settings && state.settings_sub == SettingsSub::Game {
            let px = w - 122.0;
            let py = 232.0 - state.scroll_settings;
            for (i, _) in RES_PRESETS.iter().enumerate() {
                if inside(x, y, rect(px, py + i as f32 * 28.0, 102.0, 28.0)) {
                    return Hit::SetPresetItem(i);
                }
            }
        }

        let acc_w = if state.accounts.active().is_some() { 150.0 } else { 98.0 };
        if inside(x, y, rect(20.0, 18.0, acc_w, 36.0)) {
            return Hit::Accounts;
        }
        let close_x = w - 56.0;
        let min_x = close_x - 44.0;
        if inside(x, y, rect(close_x, 18.0, 36.0, 36.0)) {
            return Hit::Close;
        }
        if inside(x, y, rect(min_x, 18.0, 36.0, 36.0)) {
            return Hit::Minimize;
        }

        let cx = w * 0.5;
        if inside(x, y, rect(cx - 196.0, 20.0, 74.0, 32.0)) {
            return Hit::TabHome;
        }
        if inside(x, y, rect(cx - 118.0, 20.0, 82.0, 32.0)) {
            return Hit::TabServers;
        }
        if inside(x, y, rect(cx + 36.0, 20.0, 84.0, 32.0)) {
            return Hit::TabSettings;
        }
        if inside(x, y, rect(cx + 124.0, 20.0, 74.0, 32.0)) {
            return Hit::TabAbout;
        }

        match state.active_tab {
            Tab::Home => {
                let hw = 340.0;
                let hh = 72.0;
                let hx = (w - hw) * 0.5;
                let hy = 98.0;
                if inside(x, y, rect(hx + hw - 56.0, hy, 56.0, hh)) {
                    return Hit::HeroChevron;
                }
                if inside(x, y, rect(hx, hy, hw - 56.0, hh)) {
                    return Hit::HeroMain;
                }
                if inside(x, y, rect(w - 64.0, 212.0, 44.0, 44.0)) {
                    return Hit::GearShortcut;
                }
                let footer_y = h - 38.0;
                if inside(x, y, rect(20.0, 212.0, w - 40.0, 44.0)) {
                    return Hit::None;
                }
                if inside(x, y, rect(20.0, 272.0, w - 40.0, footer_y - 16.0 - 272.0)) {
                    return Hit::None;
                }
            }
            Tab::Servers => {
                let refresh_x = w - 20.0 - 34.0;
                let add_x = refresh_x - 8.0 - 72.0;
                let input_w = 210.0;
                let input_x = add_x - 8.0 - input_w;
                let sync_x = input_x - 8.0 - 146.0;
                if inside(x, y, rect(sync_x, 86.0, 146.0, 34.0)) {
                    return Hit::SrvSync;
                }
                if inside(x, y, rect(input_x, 86.0, input_w, 34.0)) {
                    return Hit::SrvInput;
                }
                if inside(x, y, rect(add_x, 86.0, 72.0, 34.0)) {
                    return Hit::SrvAdd;
                }
                if inside(x, y, rect(refresh_x, 86.0, 34.0, 34.0)) {
                    return Hit::SrvRefresh;
                }
                if state.servers.is_empty() && inside(x, y, rect(20.0, 142.0, w - 40.0, 120.0)) {
                    return Hit::None;
                }
                let card_w = (w - 40.0 - 16.0 * 2.0) / 3.0;
                for (i, _) in state.servers.iter().enumerate() {
                    let col = (i % 3) as f32;
                    let row = (i / 3) as f32;
                    let cx0 = 20.0 + col * (card_w + 16.0);
                    let cy0 = 140.0 + row * 126.0;
                    if inside(x, y, rect(cx0 + card_w - 30.0, cy0 + 8.0, 22.0, 22.0)) {
                        return Hit::SrvDelete(i);
                    }
                    if inside(x, y, rect(cx0, cy0, card_w, 110.0)) {
                        return Hit::SrvPlay(i);
                    }
                }
            }
            Tab::Settings => {
                let seg_w = 240.0;
                let seg_x = w - 20.0 - seg_w;
                if inside(x, y, rect(seg_x, 86.0, 80.0, 32.0)) {
                    return Hit::SetSubGame;
                }
                if inside(x, y, rect(seg_x + 80.0, 86.0, 80.0, 32.0)) {
                    return Hit::SetSubLauncher;
                }
                if inside(x, y, rect(seg_x + 160.0, 86.0, 80.0, 32.0)) {
                    return Hit::SetSubReset;
                }
                if inside(x, y, rect(seg_x - 134.0, 88.0, 122.0, 28.0)) {
                    return Hit::SetAdvanced;
                }
                if y >= 130.0 && y <= h - 38.0 {
                    let sc = state.scroll_settings;
                    match state.settings_sub {
                        SettingsSub::Game => {
                            if inside(x, y, rect(154.0, 146.0 - sc, 108.0, 22.0)) {
                                return Hit::SetPrealloc;
                            }
                            if inside(x, y, self.slider_rect(w, sc)) {
                                return Hit::SetRamSlider;
                            }
                            if inside(x, y, rect(w - 88.0, 148.0 - sc, 68.0, 30.0)) {
                                return Hit::SetRamBox;
                            }
                            if inside(x, y, rect(122.0, 200.0 - sc, 104.0, 22.0)) {
                                return Hit::SetFullscreen;
                            }
                            if inside(x, y, rect(320.0, 200.0 - sc, 180.0, 30.0)) {
                                return Hit::SetResW;
                            }
                            if inside(x, y, rect(522.0, 200.0 - sc, 180.0, 30.0)) {
                                return Hit::SetResH;
                            }
                            if inside(x, y, rect(w - 122.0, 200.0 - sc, 102.0, 30.0)) {
                                return Hit::SetPresetsBtn;
                            }
                            if state.settings.show_advanced {
                                if inside(x, y, rect(20.0, 282.0 - sc, 210.0, 22.0)) {
                                    return Hit::SetIntelFlag;
                                }
                                if inside(x, y, rect(320.0, 270.0 - sc, w - 340.0, 32.0)) {
                                    return Hit::SetJvmInput;
                                }
                                if inside(x, y, rect(320.0, 344.0 - sc, 180.0, 32.0)) {
                                    return Hit::SetGameErr;
                                }
                                if inside(x, y, rect(320.0, 412.0 - sc, 180.0, 32.0)) {
                                    return Hit::SetGameCrash;
                                }
                                if inside(x, y, rect(320.0, 476.0 - sc, w - 340.0, 30.0)) {
                                    return Hit::SetCmdPre;
                                }
                                if inside(x, y, rect(320.0, 514.0 - sc, w - 340.0, 30.0)) {
                                    return Hit::SetCmdWrap;
                                }
                                if inside(x, y, rect(320.0, 552.0 - sc, w - 340.0, 30.0)) {
                                    return Hit::SetCmdPost;
                                }
                            }
                        }
                        SettingsSub::Launcher => {
                            let cw = (w - 340.0 - 16.0) / 3.0;
                            for i in 0..3u8 {
                                if inside(x, y, rect(320.0 + i as f32 * (cw + 8.0), 148.0 - sc, cw, 32.0)) {
                                    return Hit::SetOnLaunch(i);
                                }
                                if inside(x, y, rect(320.0 + i as f32 * (cw + 8.0), 212.0 - sc, cw, 32.0)) {
                                    return Hit::SetOnClose(i);
                                }
                                if inside(x, y, rect(320.0 + i as f32 * (cw + 8.0), 276.0 - sc, cw, 32.0)) {
                                    return Hit::SetDiscord(i);
                                }
                            }
                            if inside(x, y, rect(320.0, 340.0 - sc, 310.0, 30.0)) {
                                return Hit::SetGameDirOpen;
                            }
                            if inside(x, y, rect(640.0, 340.0 - sc, 32.0, 30.0)) {
                                return Hit::SetGameDirReset;
                            }
                            if inside(x, y, rect(320.0, 404.0 - sc, 310.0, 30.0)) {
                                return Hit::SetDownloadsDirOpen;
                            }
                            if inside(x, y, rect(640.0, 404.0 - sc, 32.0, 30.0)) {
                                return Hit::SetDownloadsDirReset;
                            }
                            if state.settings.show_advanced {
                                for i in 0..3u8 {
                                    if inside(x, y, rect(320.0 + i as f32 * (cw + 8.0), 468.0 - sc, cw, 32.0)) {
                                        return Hit::SetStartup(i);
                                    }
                                }
                                let dw4 = (w - 340.0 - 24.0) / 4.0;
                                for i in 0..4u8 {
                                    if inside(x, y, rect(320.0 + i as f32 * (dw4 + 8.0), 532.0 - sc, dw4, 32.0)) {
                                        return Hit::SetDeepBehavior(i);
                                    }
                                }
                                let dw2 = (w - 340.0 - 8.0) / 2.0;
                                for i in 0..2u8 {
                                    if inside(x, y, rect(320.0 + i as f32 * (dw2 + 8.0), 596.0 - sc, dw2, 32.0)) {
                                        return Hit::SetDeepVersion(i);
                                    }
                                }
                                if inside(x, y, rect(320.0, 660.0 - sc, 310.0, 30.0)) {
                                    return Hit::SetJreDirOpen;
                                }
                                if inside(x, y, rect(640.0, 660.0 - sc, 32.0, 30.0)) {
                                    return Hit::SetJreDirReset;
                                }
                            }
                        }
                        SettingsSub::Reset => {
                            let bw = (w - 340.0 - 16.0) / 3.0;
                            if inside(x, y, rect(320.0, 148.0, bw, 34.0)) { return Hit::ResetCfg; }
                            if inside(x, y, rect(320.0 + bw + 8.0, 148.0, bw, 34.0)) { return Hit::ResetGameCfg; }
                            if inside(x, y, rect(320.0 + (bw + 8.0) * 2.0, 148.0, bw, 34.0)) { return Hit::ResetAssets; }
                            if inside(x, y, rect(320.0, 212.0, bw, 34.0)) { return Hit::ResetDownloads; }
                            if inside(x, y, rect(320.0 + bw + 8.0, 212.0, bw, 34.0)) { return Hit::ResetJre; }
                            if inside(x, y, rect(320.0 + (bw + 8.0) * 2.0, 212.0, bw, 34.0)) { return Hit::ResetLauncherCfg; }
                            if state.settings.show_advanced {
                                if inside(x, y, rect(320.0, 286.0, bw, 34.0)) { return Hit::ResetAll; }
                                if inside(x, y, rect(320.0 + bw + 8.0, 286.0, bw, 34.0)) { return Hit::ResetGameDir; }
                                if inside(x, y, rect(320.0 + (bw + 8.0) * 2.0, 286.0, bw, 34.0)) { return Hit::ResetLauncherFull; }
                            }
                        }
                    }
                }
            }
            Tab::About => {
                let left_w = w - 320.0;
                let rx = w - 280.0;
                if inside(x, y, rect(rx, 114.0, 260.0, 34.0)) { return Hit::AboutSupport; }
                if inside(x, y, rect(rx, 156.0, 126.0, 34.0)) { return Hit::AboutDocs; }
                if inside(x, y, rect(rx + 134.0, 156.0, 126.0, 34.0)) { return Hit::AboutFaq; }
                if inside(x, y, rect(rx, 232.0, 126.0, 34.0)) { return Hit::AboutLogsDir; }
                if inside(x, y, rect(rx + 134.0, 232.0, 126.0, 34.0)) { return Hit::AboutLogsLatest; }
                if inside(x, y, rect(rx, 308.0, 126.0, 34.0)) { return Hit::AboutDiscord; }
                if inside(x, y, rect(rx + 134.0, 308.0, 126.0, 34.0)) { return Hit::AboutGithub; }
                if inside(x, y, rect(20.0, 214.0, left_w, 66.0)) { return Hit::None; }
                if inside(x, y, rect(20.0, 324.0, left_w, 178.0)) { return Hit::None; }
            }
        }

        if let Some(_) = &state.toast {
            let tr = rect(w - 310.0, h - 108.0, 290.0, 56.0);
            if inside(x, y, tr) {
                return Hit::None;
            }
        }

        Hit::DragBar
    }

    pub fn draw(&mut self, hwnd: HWND, dpi: u32, state: &UiState) {
        let Ok(rt) = self.ensure_target(hwnd, dpi) else {
            return;
        };
        let av_props = D2D1_BITMAP_PROPERTIES {
            pixelFormat: D2D1_PIXEL_FORMAT {
                format: DXGI_FORMAT_B8G8R8A8_UNORM,
                alphaMode: D2D1_ALPHA_MODE_PREMULTIPLIED,
            },
            dpiX: 96.0,
            dpiY: 96.0,
        };
        for (uuid, bgra) in &state.avatars {
            if !self.avatar_bmps.contains_key(uuid) && bgra.len() == 8 * 8 * 4 {
                if let Ok(bmp) = unsafe { rt.CreateBitmap(D2D_SIZE_U { width: 8, height: 8 }, Some(bgra.as_ptr() as *const _), 8 * 4, &av_props) } {
                    self.avatar_bmps.insert(uuid.clone(), bmp);
                }
            }
        }
        let mut rc = RECT::default();
        if unsafe { GetClientRect(hwnd, &mut rc) }.is_err() {
            return;
        }
        let scale = dpi as f32 / 96.0;
        let w = (rc.right - rc.left) as f32 / scale;
        let h = (rc.bottom - rc.top) as f32 / scale;

        let brush = |hex: u32, a: f32| -> Option<ID2D1SolidColorBrush> {
            unsafe { rt.CreateSolidColorBrush(&color(hex, a), None).ok() }
        };
        let text = |s: &str, fmt: &IDWriteTextFormat, r: D2D_RECT_F, hex: u32, a: f32| {
            if let Some(b) = brush(hex, a) {
                let wt: Vec<u16> = s.encode_utf16().collect();
                unsafe {
                    rt.DrawText(&wt, fmt, &r, &b, D2D1_DRAW_TEXT_OPTIONS_CLIP, DWRITE_MEASURING_MODE_NATURAL);
                }
            }
        };
        let fill_rr = |r: D2D1_ROUNDED_RECT, hex: u32, a: f32| {
            if let Some(b) = brush(hex, a) {
                unsafe { rt.FillRoundedRectangle(&r, &b) };
            }
        };
        let stroke_rr = |r: D2D1_ROUNDED_RECT, hex: u32, a: f32, lw: f32| {
            if let Some(b) = brush(hex, a) {
                unsafe { rt.DrawRoundedRectangle(&r, &b, lw, None) };
            }
        };
        let button = |x: f32, y: f32, bw: f32, bh: f32, label: &str, active: bool, hovered: bool, danger: bool| {
            let bg = if danger {
                if hovered { 0x4b1e24 } else { 0x35181c }
            } else if active {
                colors::SECONDARY
            } else if hovered {
                colors::BG_HOVER
            } else {
                colors::BG_ELEVATED
            };
            let brd = if danger {
                0x7a343d
            } else if active {
                colors::HIGHLIGHT
            } else {
                colors::BORDER_STRONG
            };
            let rr = rrect(x, y, bw, bh, 7.0);
            fill_rr(rr, bg, 1.0);
            stroke_rr(rr, brd, 1.0, 1.0);
            text(label, &self.fmt_btn, rect(x + 4.0, y, bw - 8.0, bh), colors::TEXT_PRIMARY, 1.0);
        };
        let checkbox = |x: f32, y: f32, label: &str, checked: bool, hovered: bool| {
            let bx = rrect(x, y + 3.0, 16.0, 16.0, 4.0);
            fill_rr(bx, if checked { colors::PRIMARY } else if hovered { colors::BG_HOVER } else { colors::BG_ELEVATED }, 1.0);
            stroke_rr(bx, if checked { colors::HIGHLIGHT } else { colors::BORDER_STRONG }, 1.0, 1.0);
            if checked {
                if let Some(b) = brush(0xffffff, 1.0) {
                    icons::draw_check(&rt, &b, x + 8.0, y + 11.0, 5.0);
                }
            }
            text(label, &self.fmt_small, rect(x + 24.0, y, 220.0, 22.0), if hovered { colors::TEXT_PRIMARY } else { 0xd2d7e2 }, 1.0);
        };
        let input_box = |x: f32, y: f32, bw: f32, bh: f32, value: &str, placeholder: &str, focused: bool| {
            let rr = rrect(x, y, bw, bh, 7.0);
            fill_rr(rr, colors::BG_SURFACE, 1.0);
            stroke_rr(rr, if focused { colors::PRIMARY } else { colors::BORDER_STRONG }, 1.0, 1.0);
            if value.is_empty() && !focused {
                text(placeholder, &self.fmt_small, rect(x + 10.0, y, bw - 20.0, bh), colors::TEXT_DIM, 1.0);
            } else {
                let shown = if focused { format!("{}|", value) } else { value.to_string() };
                text(&shown, &self.fmt_small, rect(x + 10.0, y, bw - 20.0, bh), colors::TEXT_PRIMARY, 1.0);
            }
        };

        unsafe {
            rt.BeginDraw();
            rt.Clear(Some(&color(colors::BG_BASE, 1.0)));
        }

        if let Some(wp) = &self.wall_bmp {
            let wall_h = if state.active_tab == Tab::Home { 260.0 } else { 150.0 };
            unsafe {
                rt.PushAxisAlignedClip(&rect(0.0, 0.0, w, wall_h), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
                let dest = rect(0.0, -90.0, w, w * (941.0 / 1672.0));
                rt.DrawBitmap(wp, Some(&dest), 0.34, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR, None);
                rt.PopAxisAlignedClip();
            }
            let stops = [
                D2D1_GRADIENT_STOP { position: 0.0, color: color(colors::BG_BASE, 0.25) },
                D2D1_GRADIENT_STOP { position: 0.55, color: color(colors::BG_BASE, 0.72) },
                D2D1_GRADIENT_STOP { position: 1.0, color: color(colors::BG_BASE, 1.0) },
            ];
            if let Ok(sc) = unsafe { rt.CreateGradientStopCollection(&stops, windows::Win32::Graphics::Direct2D::D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP) } {
                let lgp = D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES {
                    startPoint: D2D_POINT_2F { x: 0.0, y: 0.0 },
                    endPoint: D2D_POINT_2F { x: 0.0, y: wall_h },
                };
                if let Ok(gb) = unsafe { rt.CreateLinearGradientBrush(&lgp, None, &sc) } {
                    unsafe { rt.FillRectangle(&rect(0.0, 0.0, w, wall_h + 1.0), &gb) };
                }
            }
        }

        let acc_label = state.accounts.active().map(|a| a.username.as_str()).unwrap_or("Sign In");
        let acc_w = if state.accounts.active().is_some() { 150.0 } else { 98.0 };
        let acc_rr = rrect(20.0, 18.0, acc_w, 36.0, 8.0);
        fill_rr(acc_rr, if state.hover == Hit::Accounts || state.accounts_open { colors::BG_HOVER } else { colors::BG_ELEVATED }, 1.0);
        stroke_rr(acc_rr, colors::BORDER_STRONG, 1.0, 1.0);
        let mut drew_head = false;
        if let Some(active) = state.accounts.active() {
            if let Some(bmp) = self.avatar_bmps.get(&active.uuid) {
                let head_rr = rrect(29.0, 27.0, 18.0, 18.0, 3.0);
                let bbp = D2D1_BITMAP_BRUSH_PROPERTIES {
                    extendModeX: D2D1_EXTEND_MODE_CLAMP,
                    extendModeY: D2D1_EXTEND_MODE_CLAMP,
                    interpolationMode: D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR,
                };
                let brp = D2D1_BRUSH_PROPERTIES {
                    opacity: 1.0,
                    transform: windows::Foundation::Numerics::Matrix3x2 {
                        M11: 18.0 / 8.0,
                        M12: 0.0,
                        M21: 0.0,
                        M22: 18.0 / 8.0,
                        M31: 29.0,
                        M32: 27.0,
                    },
                };
                if let Ok(bb) = unsafe { rt.CreateBitmapBrush(bmp, Some(&bbp), Some(&brp)) } {
                    unsafe { rt.FillRoundedRectangle(&head_rr, &bb) };
                    drew_head = true;
                }
            }
        }
        if !drew_head {
            if let Some(b) = brush(colors::TEXT_PRIMARY, 1.0) {
                icons::draw_user(&rt, &b, 38.0, 36.0);
            }
        }
        text(acc_label, &self.fmt_btn, rect(48.0, 18.0, acc_w - 36.0, 36.0), colors::TEXT_PRIMARY, 1.0);

        let cx = w * 0.5;
        let nav_tab = |label: &str, x: f32, tw: f32, tab: Tab, hit: Hit| {
            let col = if state.active_tab == tab {
                colors::TEXT_PRIMARY
            } else if state.hover == hit {
                0xd4dae6
            } else {
                colors::TEXT_MUTED
            };
            text(label, &self.fmt_nav, rect(x, 20.0, tw, 32.0), col, 1.0);
        };
        nav_tab("HOME", cx - 196.0, 74.0, Tab::Home, Hit::TabHome);
        nav_tab("SERVERS", cx - 118.0, 82.0, Tab::Servers, Hit::TabServers);
        if let Some(bmp) = &self.logo_bmp {
            let lx = (cx - NAV_LOGO_DIP * 0.5).round();
            let ly = 16.0;
            let dest = rect(lx, ly, NAV_LOGO_DIP, NAV_LOGO_DIP);
            unsafe {
                rt.DrawBitmap(bmp, Some(&dest), 1.0, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR, None);
            }
        }
        nav_tab("SETTINGS", cx + 36.0, 84.0, Tab::Settings, Hit::TabSettings);
        nav_tab("ABOUT", cx + 124.0, 74.0, Tab::About, Hit::TabAbout);

        let close_x = w - 56.0;
        let min_x = close_x - 44.0;
        let min_rr = rrect(min_x, 18.0, 36.0, 36.0, 8.0);
        fill_rr(min_rr, if state.hover == Hit::Minimize { colors::BG_HOVER } else { colors::BG_ELEVATED }, 1.0);
        stroke_rr(min_rr, colors::BORDER_STRONG, 1.0, 1.0);
        if let Some(b) = brush(colors::TEXT_PRIMARY, 1.0) {
            icons::draw_minus(&rt, &b, min_x + 18.0, 36.0);
        }

        let close_rr = rrect(close_x, 18.0, 36.0, 36.0, 8.0);
        fill_rr(close_rr, if state.hover == Hit::Close { colors::CLOSE_HOVER_BG } else { colors::BG_ELEVATED }, 1.0);
        stroke_rr(close_rr, if state.hover == Hit::Close { colors::CLOSE_HOVER_BORDER } else { colors::BORDER_STRONG }, 1.0, 1.0);
        if let Some(b) = brush(colors::TEXT_PRIMARY, 1.0) {
            icons::draw_close(&rt, &b, close_x + 18.0, 36.0, 4.8);
        }

        let footer_y = h - 38.0;

        match state.active_tab {
            Tab::Home => {
                let hw = 340.0;
                let hh = 72.0;
                let hx = ((w - hw) * 0.5).round();
                let hy = 98.0;
                let hover_main = state.hover == Hit::HeroMain;
                let hover_chev = state.hover == Hit::HeroChevron;
                let pressed = state.hero_pressed && hover_main && matches!(state.hero_state, HeroState::Idle | HeroState::Error | HeroState::Crashed);

                let (glow_hex, grad_top, grad_mid, grad_bot, rim_hex, shadow_hex, base_glow_a) = match state.hero_state {
                    HeroState::Idle => {
                        if pressed {
                            (colors::PRIMARY, 0x6f93d4, 0x577ab8, 0x47679e, 0x8eaee6, 0x0f1d36, 0.03)
                        } else if hover_main {
                            (colors::PRIMARY, 0xaec3ee, 0x86abea, colors::PRIMARY, 0xd0e0fb, 0x16294a, 0.055)
                        } else {
                            (colors::PRIMARY, colors::HIGHLIGHT, colors::PRIMARY, 0x5d82c6, 0xbcd0f4, 0x16294a, 0.04)
                        }
                    }
                    HeroState::Launching => {
                        (colors::SECONDARY, 0x6f93d4, 0x4f72b0, 0x3e5c91, 0x9bb4e8, 0x0f1d36, 0.038)
                    }
                    HeroState::Running => {
                        (0x2f9e5b, 0x5fd38d, 0x2f9e5b, 0x227443, 0x8ae0ac, 0x0f3b21, 0.045)
                    }
                    HeroState::Error | HeroState::Crashed => {
                        if pressed {
                            (0xc94954, 0xc94954, 0xa6323c, 0x7a222a, 0xd47d84, 0x360d11, 0.03)
                        } else if hover_main {
                            (0xc94954, 0xf29098, 0xd85762, 0xa8343e, 0xf7b9be, 0x451217, 0.058)
                        } else {
                            (0xc94954, 0xeb7c85, 0xc94954, 0x912b35, 0xf2a5ab, 0x451217, 0.045)
                        }
                    }
                };

                for step in (1..=10).rev() {
                    let f = step as f32 / 10.0;
                    let pad = f * 24.0;
                    let rad = 10.0 + pad * 0.7;
                    let alpha = base_glow_a * (1.0 - f * 0.85);
                    fill_rr(
                        rrect(hx - pad, hy - pad * 0.68, hw + pad * 2.0, hh + pad * 1.48, rad),
                        glow_hex,
                        alpha,
                    );
                }

                let hero_rr = rrect(hx, hy, hw, hh, 10.0);
                let stops = [
                    D2D1_GRADIENT_STOP { position: 0.0, color: color(grad_top, 1.0) },
                    D2D1_GRADIENT_STOP { position: 0.52, color: color(grad_mid, 1.0) },
                    D2D1_GRADIENT_STOP { position: 1.0, color: color(grad_bot, 1.0) },
                ];
                let mut drew_grad = false;
                if let Ok(sc) = unsafe { rt.CreateGradientStopCollection(&stops, windows::Win32::Graphics::Direct2D::D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP) } {
                    let lgp = D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES {
                        startPoint: D2D_POINT_2F { x: hx, y: hy },
                        endPoint: D2D_POINT_2F { x: hx, y: hy + hh },
                    };
                    if let Ok(gb) = unsafe { rt.CreateLinearGradientBrush(&lgp, None, &sc) } {
                        unsafe { rt.FillRoundedRectangle(&hero_rr, &gb) };
                        drew_grad = true;
                    }
                }
                if !drew_grad {
                    fill_rr(hero_rr, grad_mid, 1.0);
                }

                unsafe { rt.PushAxisAlignedClip(&rect(hx + 1.0, hy + 1.0, hw - 2.0, hh - 2.0), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE) };
                if let Some(b) = brush(0xffffff, if pressed { 0.04 } else { 0.07 }) {
                    if let Ok(geo) = unsafe { self.d2d.CreatePathGeometry() } {
                        if let Ok(sink) = unsafe { geo.Open() } {
                            unsafe {
                                sink.BeginFigure(D2D_POINT_2F { x: hx - 10.0, y: hy }, windows::Win32::Graphics::Direct2D::Common::D2D1_FIGURE_BEGIN_FILLED);
                                sink.AddLine(D2D_POINT_2F { x: hx + hw * 0.58, y: hy });
                                sink.AddLine(D2D_POINT_2F { x: hx + hw * 0.24, y: hy + hh });
                                sink.AddLine(D2D_POINT_2F { x: hx - 10.0, y: hy + hh });
                                sink.EndFigure(windows::Win32::Graphics::Direct2D::Common::D2D1_FIGURE_END_CLOSED);
                                let _ = sink.Close();
                                rt.FillGeometry(&geo, &b, None);
                            }
                        }
                    }
                }
                if let Some(bmp) = &self.logo_bmp {
                    let sz = 58.0;
                    let dest = rect(hx + (hw - 56.0 - sz) * 0.5 + 14.0, hy + (hh - sz) * 0.5 + 1.0, sz, sz);
                    unsafe {
                        rt.DrawBitmap(bmp, Some(&dest), 0.14, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR, None);
                    }
                }
                if hover_chev && !matches!(state.hero_state, HeroState::Launching | HeroState::Running) {
                    fill_rr(rrect(hx + hw - 56.0, hy, 56.0, hh, 8.0), 0xffffff, 0.16);
                }
                if let Some(b) = brush(0xffffff, if pressed { 0.18 } else { 0.42 }) {
                    let ty = hy + 1.5;
                    unsafe {
                        rt.DrawLine(D2D_POINT_2F { x: hx + 10.0, y: ty }, D2D_POINT_2F { x: hx + hw - 10.0, y: ty }, &b, 1.2, None);
                    }
                }
                if let Some(b) = brush(0x0b1629, if pressed { 0.35 } else { 0.25 }) {
                    let by = hy + hh - 1.5;
                    unsafe {
                        rt.DrawLine(D2D_POINT_2F { x: hx + 10.0, y: by }, D2D_POINT_2F { x: hx + hw - 10.0, y: by }, &b, 1.5, None);
                    }
                }
                unsafe { rt.PopAxisAlignedClip() };

                stroke_rr(hero_rr, rim_hex, 0.85, 1.2);
                if let Some(div) = brush(0xffffff, 0.24) {
                    let dx = (hx + hw - 56.0).floor() + 0.5;
                    unsafe { rt.DrawLine(D2D_POINT_2F { x: dx, y: hy + 16.0 }, D2D_POINT_2F { x: dx, y: hy + hh - 16.0 }, &div, 1.0, None) };
                }
                let lbl = match state.hero_state {
                    HeroState::Launching => format!("LAUNCHING {}...", state.settings.selected_version),
                    HeroState::Running => format!("RUNNING {}", state.settings.selected_version),
                    HeroState::Error => "LAUNCH FAILED".to_string(),
                    HeroState::Crashed => format!("CRASHED {}", state.settings.selected_version),
                    HeroState::Idle => {
                        if state.accounts.active().is_some() {
                            format!("LAUNCH {}", state.settings.selected_version)
                        } else {
                            "! SIGN IN".to_string()
                        }
                    }
                };
                let text_dy = if pressed { 1.5 } else { 0.0 };
                text(&lbl, &self.fmt_hero, rect(hx + 12.0, hy + 1.5 + text_dy, hw - 68.0, hh), shadow_hex, 0.55);
                text(&lbl, &self.fmt_hero, rect(hx + 12.0, hy + text_dy, hw - 68.0, hh), 0xffffff, 1.0);
                if let Some(b) = brush(0xffffff, if matches!(state.hero_state, HeroState::Launching | HeroState::Running) { 0.45 } else { 1.0 }) {
                    icons::draw_chevron_down(&rt, &b, hx + hw - 28.0, hy + hh * 0.5, 6.0);
                }

                let (status_border, cube_col) = match state.hero_state {
                    HeroState::Error | HeroState::Crashed => (0x8f3840, 0xe06c75),
                    HeroState::Running => (0x2f8a54, 0x49c97b),
                    HeroState::Launching => (0x4e6c9e, colors::HIGHLIGHT),
                    HeroState::Idle => (colors::BORDER, colors::TEXT_MUTED),
                };
                let status_rr = rrect(20.0, 212.0, w - 40.0, 44.0, 10.0);
                fill_rr(status_rr, colors::BG_SURFACE, 1.0);
                stroke_rr(status_rr, status_border, 1.0, 1.0);
                if let Some(b) = brush(cube_col, 1.0) {
                    icons::draw_cube(&rt, &b, 42.0, 234.0, 7.5);
                }
                text(&state.status_text, &self.fmt_body_bold, rect(62.0, 212.0, w - 130.0, 44.0), colors::TEXT_PRIMARY, 1.0);
                if let Some(b) = brush(if state.hover == Hit::GearShortcut { colors::TEXT_PRIMARY } else { colors::TEXT_MUTED }, 1.0) {
                    icons::draw_gear(&rt, &b, w - 42.0, 234.0, 7.5);
                }

                let card_h = footer_y - 16.0 - 272.0;
                let card_rr = rrect(20.0, 272.0, w - 40.0, card_h, 12.0);
                fill_rr(card_rr, colors::BG_SURFACE, 1.0);
                if let Some(bp) = &self.banner_bmp {
                    let bbp = D2D1_BITMAP_BRUSH_PROPERTIES {
                        extendModeX: D2D1_EXTEND_MODE_CLAMP,
                        extendModeY: D2D1_EXTEND_MODE_CLAMP,
                        interpolationMode: D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR,
                    };
                    let b_w = w - 40.0;
                    let b_h = b_w * (1080.0 / 1920.0);
                    let oy = 272.0 - ((b_h - card_h) * 0.5).max(0.0);
                    let brp = D2D1_BRUSH_PROPERTIES {
                        opacity: 0.28,
                        transform: windows::Foundation::Numerics::Matrix3x2::translation(20.0, oy),
                    };
                    if let Ok(bb) = unsafe { rt.CreateBitmapBrush(bp, Some(&bbp), Some(&brp)) } {
                        unsafe { rt.FillRoundedRectangle(&card_rr, &bb) };
                    }
                }
                if let Some(b) = brush(colors::SECONDARY, 0.08) {
                    unsafe { rt.FillRoundedRectangle(&card_rr, &b) };
                }
                stroke_rr(card_rr, colors::BORDER, 1.0, 1.0);
                text(&format!("Launcher v{}", version::APP_VERSION), &self.fmt_title, rect(42.0, 294.0, w - 220.0, 34.0), colors::TEXT_PRIMARY, 1.0);
                text("25 DEC 2026", &self.fmt_small_right, rect(w - 190.0, 294.0, 148.0, 28.0), colors::TEXT_MUTED, 1.0);
                text(
                    "Welcome to Com!\n\nThis build includes the full Com Client launcher: Microsoft OAuth2 device code login with DPAPI storage, live server ping and servers.dat sync, managed Java 8, Mojang 1.7.10/1.8.9 downloads, Discord Rich Presence, and silent GitHub tag auto-updates.\n\nClick the arrow on the launch button to switch between 1.8.9 and 1.7.10.",
                    &self.fmt_body,
                    rect(42.0, 342.0, w - 84.0, 130.0),
                    0xd7dce6,
                    1.0,
                );
                fill_rr(rrect(42.0, footer_y - 46.0, 18.0, 18.0, 4.0), colors::PRIMARY, 1.0);
                text(&format!("Posted by {}", version::PUBLISHER), &self.fmt_small, rect(68.0, footer_y - 48.0, 220.0, 22.0), colors::TEXT_MUTED, 1.0);
            }
            Tab::Servers => {
                text("Servers", &self.fmt_title, rect(20.0, 82.0, 200.0, 38.0), colors::TEXT_PRIMARY, 1.0);
                let refresh_x = w - 20.0 - 34.0;
                let add_x = refresh_x - 8.0 - 72.0;
                let input_w = 210.0;
                let input_x = add_x - 8.0 - input_w;
                let sync_x = input_x - 8.0 - 146.0;
                button(sync_x, 86.0, 146.0, 34.0, "Sync with in-game", false, state.hover == Hit::SrvSync, false);
                input_box(input_x, 86.0, input_w, 34.0, &state.server_input, "Server address", state.focused_field == TextField::ServerAddr);
                button(add_x, 86.0, 72.0, 34.0, "+ Add", false, state.hover == Hit::SrvAdd, false);
                let rf_rr = rrect(refresh_x, 86.0, 34.0, 34.0, 7.0);
                fill_rr(rf_rr, if state.hover == Hit::SrvRefresh { colors::BG_HOVER } else { colors::BG_ELEVATED }, 1.0);
                stroke_rr(rf_rr, colors::BORDER_STRONG, 1.0, 1.0);
                if let Some(b) = brush(colors::TEXT_PRIMARY, 1.0) {
                    icons::draw_refresh(&rt, &self.d2d, &b, refresh_x + 17.0, 103.0, 6.5);
                }

                if state.servers.is_empty() {
                    let empty = rrect(20.0, 142.0, w - 40.0, 120.0, 12.0);
                    fill_rr(empty, colors::BG_SURFACE, 1.0);
                    stroke_rr(empty, colors::BORDER, 1.0, 1.0);
                    text("No servers saved yet.", &self.fmt_body_bold, rect(42.0, 168.0, 300.0, 26.0), colors::TEXT_PRIMARY, 1.0);
                    text("Type a server address above and click + Add to save it to %APPDATA%\\Com-Client\\config\\servers.json.", &self.fmt_body, rect(42.0, 198.0, w - 84.0, 40.0), colors::TEXT_MUTED, 1.0);
                } else {
                    let card_w = (w - 40.0 - 16.0 * 2.0) / 3.0;
                    for (i, srv) in state.servers.iter().enumerate() {
                        let col = (i % 3) as f32;
                        let row = (i / 3) as f32;
                        let x0 = 20.0 + col * (card_w + 16.0);
                        let y0 = 140.0 + row * 126.0;
                        let hov = state.hover == Hit::SrvPlay(i) || state.hover == Hit::SrvDelete(i);
                        let crr = rrect(x0, y0, card_w, 110.0, 10.0);
                        fill_rr(crr, if hov { colors::BG_ELEVATED } else { colors::BG_SURFACE }, 1.0);
                        stroke_rr(crr, colors::BORDER_STRONG, 1.0, 1.0);
                        if let Some(b) = brush(0x3ad17a, 1.0) {
                            unsafe { rt.FillEllipse(&D2D1_ELLIPSE { point: D2D_POINT_2F { x: x0 + 20.0, y: y0 + 20.0 }, radiusX: 4.5, radiusY: 4.5 }, &b) };
                        }
                        let online_txt = match srv.online {
                            Some(n) => format!("{} Online", n),
                            None => "Ready".to_string(),
                        };
                        text(&online_txt, &self.fmt_small, rect(x0 + 30.0, y0 + 10.0, 120.0, 20.0), colors::TEXT_PRIMARY, 1.0);
                        if hov {
                            if let Some(b) = brush(colors::TEXT_MUTED, 1.0) {
                                icons::draw_close(&rt, &b, x0 + card_w - 19.0, y0 + 19.0, 3.8);
                            }
                        }
                        let badge = rrect(x0 + 14.0, y0 + 58.0, 34.0, 34.0, 7.0);
                        fill_rr(badge, colors::SECONDARY, 0.25);
                        stroke_rr(badge, colors::PRIMARY, 0.6, 1.0);
                        if let Some(b) = brush(colors::HIGHLIGHT, 1.0) {
                            icons::draw_cube(&rt, &b, x0 + 31.0, y0 + 75.0, 8.0);
                        }
                        text(&srv.name, &self.fmt_body_bold, rect(x0 + 56.0, y0 + 56.0, card_w - 92.0, 22.0), colors::TEXT_PRIMARY, 1.0);
                        text(&srv.address, &self.fmt_small, rect(x0 + 56.0, y0 + 76.0, card_w - 92.0, 18.0), colors::TEXT_MUTED, 1.0);
                        if let Some(b) = brush(if hov { colors::HIGHLIGHT } else { colors::TEXT_MUTED }, 1.0) {
                            icons::draw_play(&rt, &self.d2d, &b, x0 + card_w - 22.0, y0 + 75.0, 7.5);
                        }
                    }
                }
            }
            Tab::Settings => {
                text("Settings", &self.fmt_title, rect(20.0, 82.0, 200.0, 38.0), colors::TEXT_PRIMARY, 1.0);
                let seg_w = 240.0;
                let seg_x = w - 20.0 - seg_w;
                checkbox(seg_x - 134.0, 91.0, "Show advanced", state.settings.show_advanced, state.hover == Hit::SetAdvanced);
                let seg_rr = rrect(seg_x, 86.0, seg_w, 32.0, 8.0);
                fill_rr(seg_rr, colors::BG_SURFACE, 1.0);
                stroke_rr(seg_rr, colors::BORDER_STRONG, 1.0, 1.0);
                for (i, (label, sub, hit)) in [
                    ("Game", SettingsSub::Game, Hit::SetSubGame),
                    ("Launcher", SettingsSub::Launcher, Hit::SetSubLauncher),
                    ("Reset", SettingsSub::Reset, Hit::SetSubReset),
                ].iter().enumerate() {
                    let sx = seg_x + i as f32 * 80.0;
                    if state.settings_sub == *sub {
                        fill_rr(rrect(sx + 2.0, 88.0, 76.0, 28.0, 6.0), colors::BG_HOVER, 1.0);
                    }
                    let col = if state.settings_sub == *sub {
                        colors::TEXT_PRIMARY
                    } else if state.hover == *hit {
                        0xd2d7e2
                    } else {
                        colors::TEXT_MUTED
                    };
                    text(label, &self.fmt_btn, rect(sx, 86.0, 80.0, 32.0), col, 1.0);
                }

                unsafe {
                    rt.PushAxisAlignedClip(&rect(0.0, 130.0, w, (footer_y - 130.0).max(1.0)), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
                }
                let sc = state.scroll_settings;
                match state.settings_sub {
                    SettingsSub::Game => {
                        text("RAM Allocation", &self.fmt_section, rect(20.0, 146.0 - sc, 130.0, 22.0), colors::TEXT_PRIMARY, 1.0);
                        checkbox(154.0, 146.0 - sc, "Preallocate", state.settings.preallocate, state.hover == Hit::SetPrealloc);
                        text("How much memory should the game use.", &self.fmt_small, rect(20.0, 168.0 - sc, 280.0, 20.0), colors::TEXT_MUTED, 1.0);

                        let sr = self.slider_rect(w, sc);
                        let sy = sr.top + (sr.bottom - sr.top) * 0.5;
                        fill_rr(rrect(sr.left, sy - 3.5, sr.right - sr.left, 7.0, 3.5), colors::BG_ELEVATED, 1.0);
                        let max_ram = state.max_ram_mb() as f32;
                        let frac = ((state.settings.ram_mb as f32 - 512.0) / (max_ram - 512.0)).clamp(0.0, 1.0);
                        let knob_x = sr.left + frac * (sr.right - sr.left);
                        fill_rr(rrect(sr.left, sy - 3.5, (knob_x - sr.left).max(7.0), 7.0, 3.5), colors::PRIMARY, 1.0);
                        if let Some(b) = brush(0xffffff, 1.0) {
                            unsafe { rt.FillEllipse(&D2D1_ELLIPSE { point: D2D_POINT_2F { x: knob_x, y: sy }, radiusX: 7.5, radiusY: 7.5 }, &b) };
                        }
                        input_box(w - 88.0, 148.0 - sc, 68.0, 30.0, &state.settings.ram_mb.to_string(), "4096", state.focused_field == TextField::RamMb);

                        text("Resolution", &self.fmt_section, rect(20.0, 200.0 - sc, 100.0, 22.0), colors::TEXT_PRIMARY, 1.0);
                        checkbox(122.0, 200.0 - sc, "Fullscreen", state.settings.fullscreen, state.hover == Hit::SetFullscreen);
                        text("What resolution should your game window be?", &self.fmt_small, rect(20.0, 222.0 - sc, 280.0, 20.0), colors::TEXT_MUTED, 1.0);
                        input_box(320.0, 200.0 - sc, 180.0, 30.0, &state.settings.res_width.to_string(), "854", state.focused_field == TextField::ResW);
                        text("x", &self.fmt_small_center, rect(500.0, 200.0 - sc, 22.0, 30.0), colors::TEXT_MUTED, 1.0);
                        input_box(522.0, 200.0 - sc, 180.0, 30.0, &state.settings.res_height.to_string(), "480", state.focused_field == TextField::ResH);
                        button(w - 122.0, 200.0 - sc, 102.0, 30.0, "Presets", state.presets_open, state.hover == Hit::SetPresetsBtn, false);

                        if state.settings.show_advanced {
                            text("JVM Arguments", &self.fmt_section, rect(20.0, 260.0 - sc, 200.0, 22.0), colors::TEXT_PRIMARY, 1.0);
                            checkbox(20.0, 282.0 - sc, "Intel Performance Flag", state.settings.intel_perf_flag, state.hover == Hit::SetIntelFlag);
                            text("What arguments should we add upon launch?", &self.fmt_small, rect(20.0, 304.0 - sc, 280.0, 20.0), colors::TEXT_MUTED, 1.0);
                            input_box(320.0, 270.0 - sc, w - 340.0, 32.0, &state.settings.jvm_args, "default", state.focused_field == TextField::JvmArgs);

                            text("On Game Error", &self.fmt_section, rect(20.0, 342.0 - sc, 200.0, 22.0), colors::TEXT_PRIMARY, 1.0);
                            text("Action when your game errors.", &self.fmt_small, rect(20.0, 364.0 - sc, 280.0, 20.0), colors::TEXT_MUTED, 1.0);
                            let err_lbl = match state.settings.on_game_error { 0 => "Ignore Game Error", _ => "Show Error Log" };
                            button(320.0, 344.0 - sc, 180.0, 32.0, err_lbl, false, state.hover == Hit::SetGameErr, false);

                            text("On Game Crash", &self.fmt_section, rect(20.0, 410.0 - sc, 200.0, 22.0), colors::TEXT_PRIMARY, 1.0);
                            text("Action when your game crashes.", &self.fmt_small, rect(20.0, 432.0 - sc, 280.0, 20.0), colors::TEXT_MUTED, 1.0);
                            let cr_lbl = match state.settings.on_game_crash { 0 => "Show Crash Prompt", 1 => "Open Crash Report", _ => "Ignore" };
                            button(320.0, 412.0 - sc, 180.0, 32.0, cr_lbl, false, state.hover == Hit::SetGameCrash, false);

                            text("Custom Commands", &self.fmt_section, rect(20.0, 476.0 - sc, 240.0, 22.0), colors::TEXT_PRIMARY, 1.0);
                            text("Pre-launch, wrapper, and post-exit commands.", &self.fmt_body, rect(20.0, 500.0 - sc, 280.0, 48.0), colors::TEXT_MUTED, 1.0);
                            input_box(320.0, 476.0 - sc, w - 340.0, 30.0, &state.settings.pre_launch_cmd, "Pre-launch command", state.focused_field == TextField::PreLaunch);
                            input_box(320.0, 514.0 - sc, w - 340.0, 30.0, &state.settings.wrapper_cmd, "Wrapper command", state.focused_field == TextField::Wrapper);
                            input_box(320.0, 552.0 - sc, w - 340.0, 30.0, &state.settings.post_exit_cmd, "Post-exit command", state.focused_field == TextField::PostExit);
                        }
                    }
                    SettingsSub::Launcher => {
                        let cw = (w - 340.0 - 16.0) / 3.0;
                        let draw_row3 = |y: f32, title: &str, desc: &str, labels: [&str; 3], active: u8, make_hit: fn(u8) -> Hit| {
                            text(title, &self.fmt_section, rect(20.0, y - sc, 260.0, 22.0), colors::TEXT_PRIMARY, 1.0);
                            text(desc, &self.fmt_small, rect(20.0, y + 22.0 - sc, 280.0, 20.0), colors::TEXT_MUTED, 1.0);
                            for i in 0..3u8 {
                                button(320.0 + i as f32 * (cw + 8.0), y + 4.0 - sc, cw, 32.0, labels[i as usize], active == i, state.hover == make_hit(i), false);
                            }
                        };
                        draw_row3(144.0, "On Game Launch", "Which action should we do upon launch?", ["Keep Open", "Minimize", "Hide"], state.settings.on_game_launch, Hit::SetOnLaunch);
                        draw_row3(208.0, "On Game Close", "Which action when you close your game?", ["Keep State", "Restore", "Close"], state.settings.on_game_close, Hit::SetOnClose);
                        draw_row3(272.0, "Discord Rich Presence", "Show your Com activity on Discord.", ["Enabled", "Hidden", "Disabled"], state.settings.discord_rpc, Hit::SetDiscord);

                        let dir_row = |y: f32, title: &str, desc: &str, val: &str, open_hit: Hit, reset_hit: Hit| {
                            text(title, &self.fmt_section, rect(20.0, y - sc, 260.0, 22.0), colors::TEXT_PRIMARY, 1.0);
                            text(desc, &self.fmt_small, rect(20.0, y + 22.0 - sc, 280.0, 20.0), colors::TEXT_MUTED, 1.0);
                            let rr = rrect(320.0, y + 4.0 - sc, 310.0, 30.0, 7.0);
                            fill_rr(rr, if state.hover == open_hit { colors::BG_HOVER } else { colors::BG_SURFACE }, 1.0);
                            stroke_rr(rr, colors::BORDER_STRONG, 1.0, 1.0);
                            if let Some(b) = brush(colors::TEXT_MUTED, 1.0) {
                                icons::draw_folder(&rt, &b, 330.0, y + 13.0 - sc, 13.0, 11.0);
                            }
                            text(val, &self.fmt_small, rect(350.0, y + 4.0 - sc, 272.0, 30.0), colors::TEXT_PRIMARY, 1.0);
                            let rrr = rrect(640.0, y + 4.0 - sc, 32.0, 30.0, 7.0);
                            fill_rr(rrr, if state.hover == reset_hit { colors::BG_HOVER } else { colors::BG_ELEVATED }, 1.0);
                            stroke_rr(rrr, colors::BORDER_STRONG, 1.0, 1.0);
                            if let Some(b) = brush(colors::TEXT_MUTED, 1.0) {
                                icons::draw_reset_arrow(&rt, &self.d2d, &b, 656.0, y + 19.0 - sc, 5.8);
                            }
                        };
                        dir_row(336.0, "Game Directory", "Isolated Minecraft folder for Com.", &state.settings.game_dir, Hit::SetGameDirOpen, Hit::SetGameDirReset);
                        dir_row(400.0, "Downloads Directory", "Folder for downloaded assets.", &state.settings.downloads_dir, Hit::SetDownloadsDirOpen, Hit::SetDownloadsDirReset);

                        if state.settings.show_advanced {
                            draw_row3(464.0, "On System Startup", "Behavior when your system starts.", ["Focus", "Open Hidden", "Keep Closed"], state.settings.on_system_startup, Hit::SetStartup);

                            text("Deep Link Behavior", &self.fmt_section, rect(20.0, 528.0 - sc, 260.0, 22.0), colors::TEXT_PRIMARY, 1.0);
                            text("Action on launch from a deep link.", &self.fmt_small, rect(20.0, 550.0 - sc, 280.0, 20.0), colors::TEXT_MUTED, 1.0);
                            let dw4 = (w - 340.0 - 24.0) / 4.0;
                            for (i, lbl) in ["Use Current", "Keep Open", "Minimize", "Hide"].iter().enumerate() {
                                button(320.0 + i as f32 * (dw4 + 8.0), 532.0 - sc, dw4, 32.0, lbl, state.settings.deep_link_behavior == i as u8, state.hover == Hit::SetDeepBehavior(i as u8), false);
                            }

                            text("Deep Link Version", &self.fmt_section, rect(20.0, 592.0 - sc, 260.0, 22.0), colors::TEXT_PRIMARY, 1.0);
                            text("Version when link omits one.", &self.fmt_small, rect(20.0, 614.0 - sc, 280.0, 20.0), colors::TEXT_MUTED, 1.0);
                            let dw2 = (w - 340.0 - 8.0) / 2.0;
                            for (i, lbl) in ["Use Selected Version", "Use Recommended Version"].iter().enumerate() {
                                button(320.0 + i as f32 * (dw2 + 8.0), 596.0 - sc, dw2, 32.0, lbl, state.settings.deep_link_version == i as u8, state.hover == Hit::SetDeepVersion(i as u8), false);
                            }
                            dir_row(656.0, "JRE Directory", "Managed Java 8 folder.", &state.settings.jre_dir, Hit::SetJreDirOpen, Hit::SetJreDirReset);
                        }
                    }
                    SettingsSub::Reset => {
                        let bw = (w - 340.0 - 16.0) / 3.0;
                        text("Reset Minecraft", &self.fmt_section, rect(20.0, 144.0, 260.0, 22.0), colors::TEXT_PRIMARY, 1.0);
                        text("Reset Minecraft directories.", &self.fmt_small, rect(20.0, 166.0, 260.0, 20.0), colors::TEXT_MUTED, 1.0);
                        button(320.0, 148.0, bw, 34.0, "Reset Config Settings", false, state.hover == Hit::ResetCfg, false);
                        button(320.0 + bw + 8.0, 148.0, bw, 34.0, "Reset Game Settings", false, state.hover == Hit::ResetGameCfg, false);
                        button(320.0 + (bw + 8.0) * 2.0, 148.0, bw, 34.0, "Reset Assets Cache", false, state.hover == Hit::ResetAssets, false);

                        text("Reset Launcher", &self.fmt_section, rect(20.0, 208.0, 260.0, 22.0), colors::TEXT_PRIMARY, 1.0);
                        text("Reset launcher directories or settings.", &self.fmt_small, rect(20.0, 230.0, 260.0, 20.0), colors::TEXT_MUTED, 1.0);
                        button(320.0, 212.0, bw, 34.0, "Reset Game Downloads", false, state.hover == Hit::ResetDownloads, false);
                        button(320.0 + bw + 8.0, 212.0, bw, 34.0, "Reset JRE Downloads", false, state.hover == Hit::ResetJre, false);
                        button(320.0 + (bw + 8.0) * 2.0, 212.0, bw, 34.0, "Reset Launcher Settings", false, state.hover == Hit::ResetLauncherCfg, false);

                        if state.settings.show_advanced {
                            text("Reset All", &self.fmt_section, rect(20.0, 282.0, 260.0, 22.0), colors::TEXT_PRIMARY, 1.0);
                            text("Warning: deletes Minecraft or launcher data. Click twice to confirm.", &self.fmt_body, rect(20.0, 306.0, 280.0, 48.0), colors::TEXT_MUTED, 1.0);
                            button(320.0, 286.0, bw, 34.0, if state.confirm_reset_all { "Click to confirm" } else { "Reset All" }, false, state.hover == Hit::ResetAll, true);
                            button(320.0 + bw + 8.0, 286.0, bw, 34.0, if state.confirm_reset_game { "Click to confirm" } else { "Reset Game Directory" }, false, state.hover == Hit::ResetGameDir, true);
                            button(320.0 + (bw + 8.0) * 2.0, 286.0, bw, 34.0, if state.confirm_reset_launcher { "Click to confirm" } else { "Reset Launcher" }, false, state.hover == Hit::ResetLauncherFull, true);
                        }
                    }
                }
                unsafe { rt.PopAxisAlignedClip() };
                let max_sc = state.max_scroll_settings();
                if max_sc > 0.0 {
                    let track_top = 136.0;
                    let track_h = footer_y - track_top - 8.0;
                    let thumb_h = (track_h * (track_h / (track_h + max_sc))).max(36.0);
                    let frac = (state.scroll_settings / max_sc).clamp(0.0, 1.0);
                    let thumb_y = track_top + frac * (track_h - thumb_h);
                    fill_rr(rrect(w - 8.0, thumb_y, 4.0, thumb_h, 2.0), colors::BORDER_STRONG, 0.9);
                }

                if state.presets_open && state.settings_sub == SettingsSub::Game {
                    let px = w - 122.0;
                    let py = 232.0 - sc;
                    let ph = RES_PRESETS.len() as f32 * 28.0;
                    fill_rr(rrect(px, py, 102.0, ph, 7.0), colors::BG_ELEVATED, 1.0);
                    stroke_rr(rrect(px, py, 102.0, ph, 7.0), colors::BORDER_STRONG, 1.0, 1.0);
                    for (i, (_, _, lbl)) in RES_PRESETS.iter().enumerate() {
                        let iy = py + i as f32 * 28.0;
                        if state.hover == Hit::SetPresetItem(i) {
                            fill_rr(rrect(px + 2.0, iy + 2.0, 98.0, 24.0, 5.0), colors::BG_HOVER, 1.0);
                        }
                        text(lbl, &self.fmt_small_center, rect(px, iy, 102.0, 28.0), colors::TEXT_PRIMARY, 1.0);
                    }
                }
            }
            Tab::About => {
                let left_w = w - 320.0;
                text("About", &self.fmt_title, rect(20.0, 82.0, 200.0, 38.0), colors::TEXT_PRIMARY, 1.0);
                text(
                    "Com is a clean native Windows launcher for Minecraft Java Edition 1.7.10 and 1.8.9. All game files stay isolated in %APPDATA%\\Com-Client, and updates arrive automatically from GitHub Releases tags.",
                    &self.fmt_body,
                    rect(20.0, 124.0, left_w, 52.0),
                    colors::TEXT_MUTED,
                    1.0,
                );

                text("Launcher", &self.fmt_section, rect(20.0, 186.0, 200.0, 22.0), colors::TEXT_PRIMARY, 1.0);
                fill_rr(rrect(20.0, 214.0, left_w, 66.0, 10.0), colors::BG_SURFACE, 1.0);
                stroke_rr(rrect(20.0, 214.0, left_w, 66.0, 10.0), colors::BORDER, 1.0, 1.0);
                let col_w = left_w / 4.0;
                for (i, (k, v)) in [
                    ("Version", version::APP_VERSION),
                    ("Branch", "main"),
                    ("Locale", state.sysinfo.locale.as_str()),
                    ("Java", state.sysinfo.java_label.as_str()),
                ].iter().enumerate() {
                    let kx = 36.0 + i as f32 * col_w;
                    text(k, &self.fmt_small, rect(kx, 226.0, col_w - 16.0, 18.0), colors::TEXT_MUTED, 1.0);
                    text(v, &self.fmt_body_bold, rect(kx, 246.0, col_w - 16.0, 22.0), colors::TEXT_PRIMARY, 1.0);
                }

                text("System", &self.fmt_section, rect(20.0, 296.0, 200.0, 22.0), colors::TEXT_PRIMARY, 1.0);
                fill_rr(rrect(20.0, 324.0, left_w, 178.0, 10.0), colors::BG_SURFACE, 1.0);
                stroke_rr(rrect(20.0, 324.0, left_w, 178.0, 10.0), colors::BORDER, 1.0, 1.0);
                for (i, (k, v, sub)) in [
                    ("CPU", state.sysinfo.cpu.as_str(), state.sysinfo.cpu_sub.as_str()),
                    ("Memory", state.sysinfo.ram_label.as_str(), "Physical RAM"),
                    ("GPU", state.sysinfo.gpu.as_str(), state.sysinfo.gpu_sub.as_str()),
                ].iter().enumerate() {
                    let ry = 338.0 + i as f32 * 54.0;
                    text(k, &self.fmt_small, rect(36.0, ry, left_w - 48.0, 16.0), colors::TEXT_MUTED, 1.0);
                    text(v, &self.fmt_body_bold, rect(36.0, ry + 15.0, left_w - 48.0, 20.0), colors::TEXT_PRIMARY, 1.0);
                    text(sub, &self.fmt_small, rect(36.0, ry + 34.0, left_w - 48.0, 16.0), colors::TEXT_DIM, 1.0);
                }

                let rx = w - 280.0;
                text("Resources", &self.fmt_section, rect(rx, 86.0, 200.0, 22.0), colors::TEXT_PRIMARY, 1.0);
                button(rx, 114.0, 260.0, 34.0, "Support", false, state.hover == Hit::AboutSupport, false);
                button(rx, 156.0, 126.0, 34.0, "Documentation", false, state.hover == Hit::AboutDocs, false);
                button(rx + 134.0, 156.0, 126.0, 34.0, "FAQ", false, state.hover == Hit::AboutFaq, false);

                text("Logs", &self.fmt_section, rect(rx, 204.0, 200.0, 22.0), colors::TEXT_PRIMARY, 1.0);
                button(rx, 232.0, 126.0, 34.0, "Logs (Folder)", false, state.hover == Hit::AboutLogsDir, false);
                button(rx + 134.0, 232.0, 126.0, 34.0, "Logs (Latest)", false, state.hover == Hit::AboutLogsLatest, false);

                text("Socials", &self.fmt_section, rect(rx, 280.0, 200.0, 22.0), colors::TEXT_PRIMARY, 1.0);
                button(rx, 308.0, 126.0, 34.0, "Discord", false, state.hover == Hit::AboutDiscord, false);
                button(rx + 134.0, 308.0, 126.0, 34.0, "GitHub", false, state.hover == Hit::AboutGithub, false);
            }
        }

        if let Some(div) = brush(colors::BORDER, 1.0) {
            let ly = footer_y.floor() + 0.5;
            unsafe { rt.DrawLine(D2D_POINT_2F { x: 0.0, y: ly }, D2D_POINT_2F { x: w, y: ly }, &div, 1.0, None) };
        }
        if let Some(bmp) = &self.logo_grey_bmp {
            let dest = rect(18.0, footer_y + 10.0, FOOTER_LOGO_DIP, FOOTER_LOGO_DIP);
            unsafe {
                rt.DrawBitmap(bmp, Some(&dest), 0.85, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR, None);
            }
        }
        text(version::APP_VERSION, &self.fmt_small, rect(42.0, footer_y, 200.0, 38.0), colors::TEXT_DIM, 1.0);
        text(version::FOOTER_DISCLAIMER, &self.fmt_small_right, rect(w - 380.0, footer_y, 360.0, 38.0), colors::TEXT_DIM, 1.0);

        if state.accounts_open {
            let acc_count = state.accounts.accounts.len();
            let dh = 64.0 + acc_count as f32 * 40.0;
            let dr = rect(20.0, 62.0, 250.0, dh);
            fill_rr(rrect(dr.left, dr.top, dr.right - dr.left, dr.bottom - dr.top, 10.0), colors::BG_SURFACE, 1.0);
            stroke_rr(rrect(dr.left, dr.top, dr.right - dr.left, dr.bottom - dr.top, 10.0), colors::BORDER_STRONG, 1.0, 1.0);
            for (i, acc) in state.accounts.accounts.iter().enumerate() {
                let ry = dr.top + 8.0 + i as f32 * 40.0;
                let active = state.accounts.selected == Some(i);
                let hov = state.hover == Hit::AccountsSelect(i) || state.hover == Hit::AccountsRemove(i);
                let bg = if active { colors::SECONDARY } else if hov { colors::BG_HOVER } else { colors::BG_ELEVATED };
                fill_rr(rrect(dr.left + 8.0, ry, dr.right - dr.left - 16.0, 34.0, 7.0), bg, if active { 0.35 } else { 1.0 });
                let mut drew_head = false;
                if let Some(bmp) = self.avatar_bmps.get(&acc.uuid) {
                    let hx = dr.left + 17.0;
                    let hy = ry + 8.0;
                    let head_rr = rrect(hx, hy, 18.0, 18.0, 3.0);
                    let bbp = D2D1_BITMAP_BRUSH_PROPERTIES {
                        extendModeX: D2D1_EXTEND_MODE_CLAMP,
                        extendModeY: D2D1_EXTEND_MODE_CLAMP,
                        interpolationMode: D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR,
                    };
                    let brp = D2D1_BRUSH_PROPERTIES {
                        opacity: 1.0,
                        transform: windows::Foundation::Numerics::Matrix3x2 {
                            M11: 18.0 / 8.0,
                            M12: 0.0,
                            M21: 0.0,
                            M22: 18.0 / 8.0,
                            M31: hx,
                            M32: hy,
                        },
                    };
                    if let Ok(bb) = unsafe { rt.CreateBitmapBrush(bmp, Some(&bbp), Some(&brp)) } {
                        unsafe { rt.FillRoundedRectangle(&head_rr, &bb) };
                        drew_head = true;
                    }
                }
                if !drew_head {
                    if let Some(b) = brush(if active { colors::HIGHLIGHT } else { colors::TEXT_PRIMARY }, 1.0) {
                        icons::draw_user(&rt, &b, dr.left + 26.0, ry + 17.0);
                    }
                }
                text(&acc.username, &self.fmt_btn_left, rect(dr.left + 44.0, ry, dr.right - dr.left - 84.0, 34.0), if active { colors::HIGHLIGHT } else { colors::TEXT_PRIMARY }, 1.0);
                let armed = matches!(state.remove_account_confirm, Some((idx, _)) if idx == i);
                let x_col = if armed {
                    0xe0525c
                } else if state.hover == Hit::AccountsRemove(i) {
                    colors::TEXT_PRIMARY
                } else {
                    colors::TEXT_MUTED
                };
                if let Some(b) = brush(x_col, 1.0) {
                    icons::draw_close(&rt, &b, dr.right - 23.0, ry + 17.0, 3.8);
                }
            }
            let add_y = dr.top + 8.0 + acc_count as f32 * 40.0;
            let row_rr = rrect(dr.left + 8.0, add_y, dr.right - dr.left - 16.0, 46.0, 8.0);
            fill_rr(row_rr, if state.hover == Hit::AccountsAddMs { colors::BG_HOVER } else { colors::BG_ELEVATED }, 1.0);
            icons::draw_ms_logo(&rt, dr.left + 22.0, add_y + 14.0, 18.0);
            text("Add a Microsoft Account", &self.fmt_btn_left, rect(dr.left + 50.0, add_y, 184.0, 46.0), colors::TEXT_PRIMARY, 1.0);
        }

        if state.ms_modal_open {
            if let Some(dim) = brush(0x000000, 0.62) {
                unsafe { rt.FillRectangle(&rect(0.0, 0.0, w, h), &dim) };
            }
            let mx = ((w - 360.0) * 0.5).round();
            let my = ((h - 410.0) * 0.5).round();
            let m_rr = rrect(mx, my, 360.0, 410.0, 14.0);
            fill_rr(m_rr, colors::BG_SURFACE, 1.0);
            stroke_rr(m_rr, colors::BORDER_STRONG, 1.0, 1.0);
            if let Some(b) = brush(if state.hover == Hit::ModalClose { colors::TEXT_PRIMARY } else { colors::TEXT_MUTED }, 1.0) {
                icons::draw_close(&rt, &b, mx + 336.0, my + 24.0, 5.0);
            }
            text("Sign in with Microsoft", &self.fmt_hero, rect(mx + 20.0, my + 26.0, 320.0, 32.0), colors::TEXT_PRIMARY, 1.0);

            let qr_box = rrect(mx + 108.0, my + 74.0, 144.0, 144.0, 10.0);
            if !state.ms_error.is_empty() {
                fill_rr(qr_box, colors::BG_ELEVATED, 1.0);
                stroke_rr(qr_box, 0x7a343d, 1.0, 1.0);
                if let Some(b) = brush(0xe06c75, 1.0) {
                    icons::draw_close(&rt, &b, mx + 180.0, my + 138.0, 16.0);
                }
                text("Sign-in unavailable", &self.fmt_small_center, rect(mx + 114.0, my + 178.0, 132.0, 22.0), colors::TEXT_MUTED, 1.0);
            } else if state.ms_loading || state.ms_code.is_empty() {
                fill_rr(qr_box, colors::BG_ELEVATED, 1.0);
                stroke_rr(qr_box, colors::BORDER_STRONG, 1.0, 1.0);
                text("Requesting code...", &self.fmt_small_center, rect(mx + 114.0, my + 134.0, 132.0, 24.0), colors::TEXT_MUTED, 1.0);
            } else {
                fill_rr(qr_box, 0xffffff, 1.0);
                if let Ok(qr) = qrcode::QrCode::new(format!("{}?otc={}", state.ms_uri, state.ms_code).as_bytes()) {
                    let dim_n = qr.width() as usize;
                    let cell = 124.0 / dim_n as f32;
                    let ox = mx + 118.0;
                    let oy = my + 84.0;
                    if let Some(b) = brush(0x111318, 1.0) {
                        let mods = qr.to_colors();
                        for r in 0..dim_n {
                            for c in 0..dim_n {
                                if mods[r * dim_n + c] == qrcode::Color::Dark {
                                    unsafe {
                                        rt.FillRectangle(&rect(ox + c as f32 * cell, oy + r as f32 * cell, cell + 0.15, cell + 0.15), &b);
                                    }
                                }
                            }
                        }
                    }
                }
            }

            if !state.ms_error.is_empty() {
                button(mx + 120.0, my + 240.0, 120.0, 34.0, "Retry", false, state.hover == Hit::ModalRetry, false);
            } else if !state.ms_code.is_empty() {
                let (code_x, code_w, copy_x) = self.ms_code_group(mx, &state.ms_code);
                text(&state.ms_code, &self.fmt_code, rect(code_x - 16.0, my + 240.0, code_w + 32.0, 34.0), colors::TEXT_PRIMARY, 1.0);
                if let Some(b) = brush(if state.hover == Hit::ModalCopyCode { colors::HIGHLIGHT } else { colors::TEXT_MUTED }, 1.0) {
                    icons::draw_copy(&rt, &b, copy_x, my + 250.0);
                }
            } else {
                text("...", &self.fmt_code, rect(mx + 80.0, my + 240.0, 200.0, 34.0), colors::TEXT_MUTED, 1.0);
            }

            let mm = state.ms_expires_left / 60;
            let ss = state.ms_expires_left % 60;
            if state.ms_error.is_empty() && !state.ms_loading {
                fill_rr(rrect(mx + 122.0, my + 284.0, 116.0, 22.0, 11.0), colors::BG_ELEVATED, 1.0);
                text(&format!("Expires in {:02}:{:02}", mm, ss), &self.fmt_small_center, rect(mx + 122.0, my + 284.0, 116.0, 22.0), colors::TEXT_MUTED, 1.0);
            }
            let link_col = if state.hover == Hit::ModalOpenLink { 0xc3d5f7 } else { colors::HIGHLIGHT };
            text(&state.ms_uri, &self.fmt_small_center, rect(mx + 24.0, my + 318.0, 312.0, 22.0), link_col, 1.0);
            let foot_msg = if !state.ms_error.is_empty() {
                state.ms_error.as_str()
            } else {
                "Scan the QR code or enter the code above in your browser."
            };
            text(foot_msg, &self.fmt_body_center, rect(mx + 26.0, my + 344.0, 308.0, 54.0), colors::TEXT_MUTED, 1.0);
        }

        if let Some(t) = &state.toast {
            let tr = rect(w - 310.0, h - 108.0, 290.0, 56.0);
            fill_rr(rrect(tr.left, tr.top, 290.0, 56.0, 10.0), colors::BG_ELEVATED, 1.0);
            stroke_rr(rrect(tr.left, tr.top, 290.0, 56.0, 10.0), colors::PRIMARY, 0.75, 1.0);
            if let Some(b) = brush(colors::PRIMARY, 1.0) {
                icons::draw_check(&rt, &b, tr.left + 22.0, tr.top + 28.0, 6.5);
            }
            text(&t.title, &self.fmt_body_bold, rect(tr.left + 40.0, tr.top + 8.0, 218.0, 22.0), colors::TEXT_PRIMARY, 1.0);
            text(&t.subtitle, &self.fmt_small, rect(tr.left + 40.0, tr.top + 28.0, 218.0, 20.0), colors::TEXT_MUTED, 1.0);
            if let Some(b) = brush(colors::TEXT_MUTED, 1.0) {
                icons::draw_close(&rt, &b, tr.right - 17.0, tr.top + 17.0, 4.0);
            }
        }

        if !state.ms_modal_open && (state.hover == Hit::Minimize || state.hover == Hit::Close) {
            let (tx, tw, label) = if state.hover == Hit::Minimize {
                (min_x - 18.0, 72.0, "Minimize")
            } else {
                (close_x - 10.0, 56.0, "Close")
            };
            let ty = 62.0;
            fill_rr(rrect(tx, ty, tw, 28.0, 7.0), colors::BG_ELEVATED, 1.0);
            stroke_rr(rrect(tx, ty, tw, 28.0, 7.0), colors::BORDER_STRONG, 1.0, 1.0);
            text(label, &self.fmt_tooltip, rect(tx, ty, tw, 28.0), colors::TEXT_PRIMARY, 1.0);
        }

        if unsafe { rt.EndDraw(None, None) }.is_err() {
            self.discard();
        }
    }
}