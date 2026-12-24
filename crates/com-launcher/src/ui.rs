use com_shared::{colors, version};
use windows::Win32::Foundation::{HWND, RECT};
use windows::Win32::Graphics::Direct2D::Common::{
    D2D1_ALPHA_MODE_PREMULTIPLIED, D2D1_COLOR_F, D2D1_PIXEL_FORMAT, D2D_POINT_2F, D2D_RECT_F,
    D2D_SIZE_U,
};
use windows::Win32::Graphics::Direct2D::{
    D2D1CreateFactory, ID2D1Bitmap, ID2D1Factory, ID2D1HwndRenderTarget, ID2D1SolidColorBrush,
    D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, D2D1_BITMAP_PROPERTIES, D2D1_DRAW_TEXT_OPTIONS_NONE,
    D2D1_FACTORY_TYPE_SINGLE_THREADED, D2D1_HWND_RENDER_TARGET_PROPERTIES,
    D2D1_PRESENT_OPTIONS_NONE, D2D1_RENDER_TARGET_PROPERTIES, D2D1_ROUNDED_RECT,
};
use windows::Win32::Graphics::DirectWrite::{
    DWriteCreateFactory, IDWriteFactory, IDWriteTextFormat, DWRITE_FACTORY_TYPE_SHARED,
    DWRITE_FONT_STRETCH_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_WEIGHT_BOLD,
    DWRITE_FONT_WEIGHT_MEDIUM, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_WEIGHT_SEMI_BOLD,
    DWRITE_PARAGRAPH_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_NEAR,
    DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_TEXT_ALIGNMENT_TRAILING,
};
use windows::Win32::Graphics::Dxgi::Common::DXGI_FORMAT_B8G8R8A8_UNORM;
use windows::Win32::UI::WindowsAndMessaging::GetClientRect;

use crate::win::wide;

const LOGO_PNG: &[u8] = include_bytes!("../../../assets/logo.png");
const LOGO_GREY_PNG: &[u8] = include_bytes!("../../../assets/logo-grey.png");

pub const BASE_WIDTH: i32 = 960;
pub const BASE_HEIGHT: i32 = 600;

#[derive(Clone, Copy, PartialEq, Eq)]
pub enum Tab {
    Home,
    Servers,
    Settings,
    About,
}

#[derive(Clone, Copy, PartialEq, Eq)]
pub enum Hit {
    None,
    DragBar,
    Accounts,
    TabHome,
    TabServers,
    TabSettings,
    TabAbout,
    Minimize,
    Close,
    HeroMain,
    HeroChevron,
    GearShortcut,
}

#[derive(Clone, Copy, PartialEq, Eq)]
pub enum McVersion {
    V189,
    V1710,
}

impl McVersion {
    pub fn label(self) -> &'static str {
        match self {
            McVersion::V189 => "1.8.9",
            McVersion::V1710 => "1.7.10",
        }
    }

    pub fn toggle(self) -> Self {
        match self {
            McVersion::V189 => McVersion::V1710,
            McVersion::V1710 => McVersion::V189,
        }
    }
}

pub struct UiState {
    pub active_tab: Tab,
    pub hover: Hit,
    pub mc_version: McVersion,
}

impl Default for UiState {
    fn default() -> Self {
        Self {
            active_tab: Tab::Home,
            hover: Hit::None,
            mc_version: McVersion::V189,
        }
    }
}

pub struct Renderer {
    d2d: ID2D1Factory,
    dwrite: IDWriteFactory,
    rt: Option<ID2D1HwndRenderTarget>,
    logo: Option<ID2D1Bitmap>,
    logo_grey: Option<ID2D1Bitmap>,
    fmt_nav: IDWriteTextFormat,
    fmt_btn: IDWriteTextFormat,
    fmt_hero: IDWriteTextFormat,
    fmt_title: IDWriteTextFormat,
    fmt_body: IDWriteTextFormat,
    fmt_body_bold: IDWriteTextFormat,
    fmt_small: IDWriteTextFormat,
    fmt_tooltip: IDWriteTextFormat,
    fmt_icon: IDWriteTextFormat,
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
    D2D_RECT_F {
        left: x,
        top: y,
        right: x + w,
        bottom: y + h,
    }
}

fn rrect(x: f32, y: f32, w: f32, h: f32, r: f32) -> D2D1_ROUNDED_RECT {
    D2D1_ROUNDED_RECT {
        rect: rect(x, y, w, h),
        radiusX: r,
        radiusY: r,
    }
}

fn inside(x: f32, y: f32, r: D2D_RECT_F) -> bool {
    x >= r.left && x <= r.right && y >= r.top && y <= r.bottom
}

fn decode_png_bgra(bytes: &[u8]) -> Option<(u32, u32, Vec<u8>)> {
    let decoder = png::Decoder::new(std::io::Cursor::new(bytes));
    let mut reader = decoder.read_info().ok()?;
    let buf_size = reader.output_buffer_size()?;
    let mut buf = vec![0u8; buf_size];
    let info = reader.next_frame(&mut buf).ok()?;
    let src = &buf[..info.buffer_size()];
    let w = info.width;
    let h = info.height;
    let mut out = vec![0u8; (w * h * 4) as usize];
    match info.color_type {
        png::ColorType::Rgba => {
            for i in 0..(w * h) as usize {
                let r = src[i * 4] as u32;
                let g = src[i * 4 + 1] as u32;
                let b = src[i * 4 + 2] as u32;
                let a = src[i * 4 + 3] as u32;
                out[i * 4] = ((b * a + 127) / 255) as u8;
                out[i * 4 + 1] = ((g * a + 127) / 255) as u8;
                out[i * 4 + 2] = ((r * a + 127) / 255) as u8;
                out[i * 4 + 3] = a as u8;
            }
        }
        png::ColorType::Rgb => {
            for i in 0..(w * h) as usize {
                out[i * 4] = src[i * 3 + 2];
                out[i * 4 + 1] = src[i * 3 + 1];
                out[i * 4 + 2] = src[i * 3];
                out[i * 4 + 3] = 255;
            }
        }
        _ => return None,
    }
    Some((w, h, out))
}

fn make_format(
    dw: &IDWriteFactory,
    family: &str,
    size: f32,
    weight: windows::Win32::Graphics::DirectWrite::DWRITE_FONT_WEIGHT,
    halign: windows::Win32::Graphics::DirectWrite::DWRITE_TEXT_ALIGNMENT,
    valign: windows::Win32::Graphics::DirectWrite::DWRITE_PARAGRAPH_ALIGNMENT,
) -> IDWriteTextFormat {
    let fam = wide(family);
    let loc = wide("en-us");
    let fmt = unsafe {
        dw.CreateTextFormat(
            windows::core::PCWSTR(fam.as_ptr()),
            None,
            weight,
            DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL,
            size,
            windows::core::PCWSTR(loc.as_ptr()),
        )
    }
    .expect("dwrite format");
    unsafe {
        let _ = fmt.SetTextAlignment(halign);
        let _ = fmt.SetParagraphAlignment(valign);
    }
    fmt
}

impl Renderer {
    pub fn new() -> windows::core::Result<Self> {
        let d2d: ID2D1Factory = unsafe { D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, None)? };
        let dwrite: IDWriteFactory = unsafe { DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED)? };
        let fmt_nav = make_format(
            &dwrite,
            "Segoe UI",
            12.5,
            DWRITE_FONT_WEIGHT_BOLD,
            DWRITE_TEXT_ALIGNMENT_CENTER,
            DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
        );
        let fmt_btn = make_format(
            &dwrite,
            "Segoe UI",
            12.5,
            DWRITE_FONT_WEIGHT_SEMI_BOLD,
            DWRITE_TEXT_ALIGNMENT_CENTER,
            DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
        );
        let fmt_hero = make_format(
            &dwrite,
            "Segoe UI",
            22.0,
            DWRITE_FONT_WEIGHT_BOLD,
            DWRITE_TEXT_ALIGNMENT_CENTER,
            DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
        );
        let fmt_title = make_format(
            &dwrite,
            "Segoe UI",
            26.0,
            DWRITE_FONT_WEIGHT_BOLD,
            DWRITE_TEXT_ALIGNMENT_LEADING,
            DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
        );
        let fmt_body = make_format(
            &dwrite,
            "Segoe UI",
            13.0,
            DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_TEXT_ALIGNMENT_LEADING,
            DWRITE_PARAGRAPH_ALIGNMENT_NEAR,
        );
        let fmt_body_bold = make_format(
            &dwrite,
            "Segoe UI",
            13.5,
            DWRITE_FONT_WEIGHT_SEMI_BOLD,
            DWRITE_TEXT_ALIGNMENT_LEADING,
            DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
        );
        let fmt_small = make_format(
            &dwrite,
            "Segoe UI",
            11.5,
            DWRITE_FONT_WEIGHT_MEDIUM,
            DWRITE_TEXT_ALIGNMENT_LEADING,
            DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
        );
        let fmt_tooltip = make_format(
            &dwrite,
            "Segoe UI",
            11.5,
            DWRITE_FONT_WEIGHT_SEMI_BOLD,
            DWRITE_TEXT_ALIGNMENT_CENTER,
            DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
        );
        let fmt_icon = make_format(
            &dwrite,
            "Segoe MDL2 Assets",
            13.0,
            DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_TEXT_ALIGNMENT_CENTER,
            DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
        );
        Ok(Self {
            d2d,
            dwrite,
            rt: None,
            logo: None,
            logo_grey: None,
            fmt_nav,
            fmt_btn,
            fmt_hero,
            fmt_title,
            fmt_body,
            fmt_body_bold,
            fmt_small,
            fmt_tooltip,
            fmt_icon,
        })
    }

    pub fn discard(&mut self) {
        self.logo = None;
        self.logo_grey = None;
        self.rt = None;
    }

    fn upload_png(rt: &ID2D1HwndRenderTarget, bytes: &[u8]) -> Option<ID2D1Bitmap> {
        let (w, h, bgra) = decode_png_bgra(bytes)?;
        let props = D2D1_BITMAP_PROPERTIES {
            pixelFormat: D2D1_PIXEL_FORMAT {
                format: DXGI_FORMAT_B8G8R8A8_UNORM,
                alphaMode: D2D1_ALPHA_MODE_PREMULTIPLIED,
            },
            dpiX: 96.0,
            dpiY: 96.0,
        };
        unsafe {
            rt.CreateBitmap(
                D2D_SIZE_U { width: w, height: h },
                Some(bgra.as_ptr() as *const _),
                w * 4,
                &props,
            )
            .ok()
        }
    }

    fn ensure_target(&mut self, hwnd: HWND, dpi: u32) -> windows::core::Result<ID2D1HwndRenderTarget> {
        if let Some(rt) = &self.rt {
            return Ok(rt.clone());
        }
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
        let dpi_f = dpi as f32;
        unsafe { rt.SetDpi(dpi_f, dpi_f) };
        self.logo = Self::upload_png(&rt, LOGO_PNG);
        self.logo_grey = Self::upload_png(&rt, LOGO_GREY_PNG);
        self.rt = Some(rt.clone());
        Ok(rt)
    }

    pub fn resize(&self, w: u32, h: u32, dpi: u32) {
        if let Some(rt) = &self.rt {
            unsafe {
                let _ = rt.Resize(&D2D_SIZE_U {
                    width: w.max(1),
                    height: h.max(1),
                });
                let dpi_f = dpi as f32;
                rt.SetDpi(dpi_f, dpi_f);
            }
        }
    }

    pub fn hit_test(&self, state: &UiState, x_dip: f32, y_dip: f32, w_dip: f32) -> Hit {
        let accounts = rect(20.0, 18.0, 96.0, 36.0);
        if inside(x_dip, y_dip, accounts) {
            return Hit::Accounts;
        }
        let close = rect(w_dip - 20.0 - 36.0, 18.0, 36.0, 36.0);
        if inside(x_dip, y_dip, close) {
            return Hit::Close;
        }
        let min = rect(w_dip - 20.0 - 36.0 - 8.0 - 36.0, 18.0, 36.0, 36.0);
        if inside(x_dip, y_dip, min) {
            return Hit::Minimize;
        }
        let cx = w_dip * 0.5;
        if inside(x_dip, y_dip, rect(cx - 196.0, 20.0, 74.0, 32.0)) {
            return Hit::TabHome;
        }
        if inside(x_dip, y_dip, rect(cx - 118.0, 20.0, 82.0, 32.0)) {
            return Hit::TabServers;
        }
        if inside(x_dip, y_dip, rect(cx + 36.0, 20.0, 84.0, 32.0)) {
            return Hit::TabSettings;
        }
        if inside(x_dip, y_dip, rect(cx + 124.0, 20.0, 74.0, 32.0)) {
            return Hit::TabAbout;
        }
        if state.active_tab == Tab::Home {
            let hw = 340.0;
            let hh = 72.0;
            let hx = (w_dip - hw) * 0.5;
            let hy = 98.0;
            if inside(x_dip, y_dip, rect(hx + hw - 56.0, hy, 56.0, hh)) {
                return Hit::HeroChevron;
            }
            if inside(x_dip, y_dip, rect(hx, hy, hw - 56.0, hh)) {
                return Hit::HeroMain;
            }
            let gear = rect(w_dip - 20.0 - 44.0, 212.0, 44.0, 44.0);
            if inside(x_dip, y_dip, gear) {
                return Hit::GearShortcut;
            }
        }
        if y_dip <= 70.0 {
            return Hit::DragBar;
        }
        Hit::None
    }

    pub fn draw(&mut self, hwnd: HWND, dpi: u32, state: &UiState) {
        let Ok(rt) = self.ensure_target(hwnd, dpi) else {
            return;
        };
        let mut rc = RECT::default();
        if unsafe { GetClientRect(hwnd, &mut rc) }.is_err() {
            return;
        }
        let scale = dpi as f32 / 96.0;
        let w = (rc.right - rc.left) as f32 / scale;
        let h = (rc.bottom - rc.top) as f32 / scale;

        let make_brush = |hex: u32, a: f32| -> Option<ID2D1SolidColorBrush> {
            unsafe { rt.CreateSolidColorBrush(&color(hex, a), None).ok() }
        };

        let draw_text = |text: &str, fmt: &IDWriteTextFormat, r: D2D_RECT_F, hex: u32, a: f32| {
            if let Some(brush) = make_brush(hex, a) {
                let wtxt: Vec<u16> = text.encode_utf16().collect();
                unsafe {
                    rt.DrawText(
                        &wtxt,
                        fmt,
                        &r,
                        &brush,
                        D2D1_DRAW_TEXT_OPTIONS_NONE,
                        windows::Win32::Graphics::DirectWrite::DWRITE_MEASURING_MODE_NATURAL,
                    );
                }
            }
        };

        let fill_round = |r: D2D1_ROUNDED_RECT, hex: u32, a: f32| {
            if let Some(brush) = make_brush(hex, a) {
                unsafe { rt.FillRoundedRectangle(&r, &brush) };
            }
        };

        let stroke_round = |r: D2D1_ROUNDED_RECT, hex: u32, a: f32, width: f32| {
            if let Some(brush) = make_brush(hex, a) {
                unsafe { rt.DrawRoundedRectangle(&r, &brush, width, None) };
            }
        };

        let _ = &self.dwrite;

        unsafe {
            rt.BeginDraw();
            rt.Clear(Some(&color(colors::BG_BASE, 1.0)));
        }

        if let Some(tint) = make_brush(colors::SECONDARY, 0.08) {
            unsafe { rt.FillRectangle(&rect(0.0, 0.0, w, 190.0), &tint) };
        }
        if let Some(fade) = make_brush(colors::BG_BASE, 0.72) {
            unsafe { rt.FillRectangle(&rect(0.0, 72.0, w, 118.0), &fade) };
        }

        let acc_bg = if state.hover == Hit::Accounts {
            colors::BG_HOVER
        } else {
            colors::BG_ELEVATED
        };
        let acc_rr = rrect(20.0, 18.0, 96.0, 36.0, 8.0);
        fill_round(acc_rr, acc_bg, 1.0);
        stroke_round(acc_rr, colors::BORDER_STRONG, 1.0, 1.0);
        draw_text("\u{E77B}", &self.fmt_icon, rect(28.0, 18.0, 22.0, 36.0), colors::TEXT_PRIMARY, 1.0);
        draw_text("Sign In", &self.fmt_btn, rect(46.0, 18.0, 62.0, 36.0), colors::TEXT_PRIMARY, 1.0);

        let cx = w * 0.5;
        let draw_tab = |label: &str, x: f32, tw: f32, tab: Tab, hit: Hit| {
            let active = state.active_tab == tab;
            let hovered = state.hover == hit;
            let col = if active {
                colors::TEXT_PRIMARY
            } else if hovered {
                0xd2d7e2
            } else {
                colors::TEXT_MUTED
            };
            draw_text(label, &self.fmt_nav, rect(x, 20.0, tw, 32.0), col, 1.0);
        };
        draw_tab("HOME", cx - 196.0, 74.0, Tab::Home, Hit::TabHome);
        draw_tab("SERVERS", cx - 118.0, 82.0, Tab::Servers, Hit::TabServers);
        if let Some(bmp) = &self.logo {
            let size = 40.0;
            let dest = rect(cx - size * 0.5, 16.0, size, size);
            unsafe {
                rt.DrawBitmap(bmp, Some(&dest), 1.0, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, None);
            }
        }
        draw_tab("SETTINGS", cx + 36.0, 84.0, Tab::Settings, Hit::TabSettings);
        draw_tab("ABOUT", cx + 124.0, 74.0, Tab::About, Hit::TabAbout);

        let close_x = w - 20.0 - 36.0;
        let min_x = close_x - 8.0 - 36.0;
        let min_rr = rrect(min_x, 18.0, 36.0, 36.0, 8.0);
        fill_round(
            min_rr,
            if state.hover == Hit::Minimize { colors::BG_HOVER } else { colors::BG_ELEVATED },
            1.0,
        );
        stroke_round(min_rr, colors::BORDER_STRONG, 1.0, 1.0);
        draw_text("\u{E921}", &self.fmt_icon, rect(min_x, 18.0, 36.0, 36.0), colors::TEXT_PRIMARY, 1.0);

        let close_rr = rrect(close_x, 18.0, 36.0, 36.0, 8.0);
        fill_round(
            close_rr,
            if state.hover == Hit::Close { colors::CLOSE_HOVER_BG } else { colors::BG_ELEVATED },
            1.0,
        );
        stroke_round(
            close_rr,
            if state.hover == Hit::Close { colors::CLOSE_HOVER_BORDER } else { colors::BORDER_STRONG },
            1.0,
            1.0,
        );
        draw_text("\u{E8BB}", &self.fmt_icon, rect(close_x, 18.0, 36.0, 36.0), colors::TEXT_PRIMARY, 1.0);

        match state.active_tab {
            Tab::Home => {
                let hw = 340.0;
                let hh = 72.0;
                let hx = (w - hw) * 0.5;
                let hy = 98.0;
                let hero_bg = match state.hover {
                    Hit::HeroMain => colors::HIGHLIGHT,
                    Hit::HeroChevron => colors::PRIMARY,
                    _ => colors::PRIMARY,
                };
                let hero_rr = rrect(hx, hy, hw, hh, 10.0);
                fill_round(hero_rr, hero_bg, 1.0);
                if state.hover == Hit::HeroChevron {
                    fill_round(rrect(hx + hw - 56.0, hy, 56.0, hh, 10.0), colors::HIGHLIGHT, 1.0);
                }
                stroke_round(hero_rr, colors::HIGHLIGHT, 0.9, 1.5);
                if let Some(div) = make_brush(colors::SECONDARY, 0.85) {
                    unsafe {
                        rt.DrawLine(
                            D2D_POINT_2F { x: hx + hw - 56.0, y: hy + 14.0 },
                            D2D_POINT_2F { x: hx + hw - 56.0, y: hy + hh - 14.0 },
                            &div,
                            1.0,
                            None,
                        );
                    }
                }
                let label = format!("LAUNCH {}", state.mc_version.label());
                draw_text(&label, &self.fmt_hero, rect(hx + 16.0, hy, hw - 72.0, hh), 0xffffff, 1.0);
                draw_text("\u{E70D}", &self.fmt_icon, rect(hx + hw - 56.0, hy, 56.0, hh), 0xffffff, 1.0);

                let status_rr = rrect(20.0, 212.0, w - 40.0, 44.0, 10.0);
                fill_round(status_rr, colors::BG_SURFACE, 1.0);
                stroke_round(status_rr, colors::BORDER, 1.0, 1.0);
                draw_text("\u{E734}", &self.fmt_icon, rect(32.0, 212.0, 24.0, 44.0), colors::TEXT_MUTED, 1.0);
                draw_text("Launch game to view details.", &self.fmt_body_bold, rect(62.0, 212.0, w - 130.0, 44.0), colors::TEXT_PRIMARY, 1.0);
                let gear_col = if state.hover == Hit::GearShortcut { colors::TEXT_PRIMARY } else { colors::TEXT_MUTED };
                draw_text("\u{E713}", &self.fmt_icon, rect(w - 64.0, 212.0, 44.0, 44.0), gear_col, 1.0);

                let card_rr = rrect(20.0, 272.0, w - 40.0, h - 272.0 - 52.0, 12.0);
                fill_round(card_rr, colors::BG_SURFACE, 1.0);
                stroke_round(card_rr, colors::BORDER, 1.0, 1.0);
                draw_text(
                    &format!("Launcher v{}", version::APP_VERSION),
                    &self.fmt_title,
                    rect(42.0, 294.0, w - 220.0, 34.0),
                    colors::TEXT_PRIMARY,
                    1.0,
                );
                let right_fmt = make_format(
                    &self.dwrite,
                    "Segoe UI",
                    12.0,
                    DWRITE_FONT_WEIGHT_SEMI_BOLD,
                    DWRITE_TEXT_ALIGNMENT_TRAILING,
                    DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
                );
                draw_text("25 DEC 2026", &right_fmt, rect(w - 190.0, 294.0, 148.0, 28.0), colors::TEXT_MUTED, 1.0);
                draw_text(
                    "Welcome to com!\n\nThis is the Phase 1 launcher shell built in native Rust with Direct2D.\nClick the arrow on the launch button to switch between 1.8.9 and 1.7.10.",
                    &self.fmt_body,
                    rect(42.0, 342.0, w - 84.0, 140.0),
                    0xd5dae5,
                    1.0,
                );
                draw_text(
                    &format!("Posted by {}", version::PUBLISHER),
                    &self.fmt_small,
                    rect(42.0, h - 94.0, 260.0, 22.0),
                    colors::TEXT_MUTED,
                    1.0,
                );
            }
            Tab::Servers => {
                draw_text("Servers", &self.fmt_title, rect(28.0, 86.0, 300.0, 38.0), colors::TEXT_PRIMARY, 1.0);
                let card = rrect(28.0, 140.0, w - 56.0, h - 200.0, 12.0);
                fill_round(card, colors::BG_SURFACE, 1.0);
                stroke_round(card, colors::BORDER, 1.0, 1.0);
                draw_text(
                    "Server list cards, live 1.7.10/1.8.9 status ping, and in-game servers.dat sync are planned for Phase 2.",
                    &self.fmt_body,
                    rect(50.0, 168.0, w - 100.0, 80.0),
                    colors::TEXT_MUTED,
                    1.0,
                );
            }
            Tab::Settings => {
                draw_text("Settings", &self.fmt_title, rect(28.0, 86.0, 300.0, 38.0), colors::TEXT_PRIMARY, 1.0);
                let card = rrect(28.0, 140.0, w - 56.0, h - 200.0, 12.0);
                fill_round(card, colors::BG_SURFACE, 1.0);
                stroke_round(card, colors::BORDER, 1.0, 1.0);
                draw_text(
                    "Game, Launcher, and Reset settings tabs (with Show advanced toggle) are planned for Phase 2.\nDefault data root: %APPDATA%\\com-client\\",
                    &self.fmt_body,
                    rect(50.0, 168.0, w - 100.0, 80.0),
                    colors::TEXT_MUTED,
                    1.0,
                );
            }
            Tab::About => {
                draw_text("About", &self.fmt_title, rect(28.0, 86.0, 300.0, 38.0), colors::TEXT_PRIMARY, 1.0);
                draw_text(
                    "com is a clean Windows launcher for Minecraft Java Edition 1.7.10 and 1.8.9.",
                    &self.fmt_body,
                    rect(28.0, 130.0, w - 56.0, 28.0),
                    colors::TEXT_MUTED,
                    1.0,
                );
                let card = rrect(28.0, 174.0, 520.0, 74.0, 10.0);
                fill_round(card, colors::BG_SURFACE, 1.0);
                stroke_round(card, colors::BORDER, 1.0, 1.0);
                draw_text("Version", &self.fmt_small, rect(48.0, 186.0, 120.0, 20.0), colors::TEXT_MUTED, 1.0);
                draw_text(version::APP_VERSION, &self.fmt_body_bold, rect(48.0, 208.0, 120.0, 24.0), colors::TEXT_PRIMARY, 1.0);
                draw_text("Branch", &self.fmt_small, rect(190.0, 186.0, 100.0, 20.0), colors::TEXT_MUTED, 1.0);
                draw_text("main", &self.fmt_body_bold, rect(190.0, 208.0, 100.0, 24.0), colors::TEXT_PRIMARY, 1.0);
                draw_text("Locale", &self.fmt_small, rect(310.0, 186.0, 100.0, 20.0), colors::TEXT_MUTED, 1.0);
                draw_text("en-US", &self.fmt_body_bold, rect(310.0, 208.0, 100.0, 24.0), colors::TEXT_PRIMARY, 1.0);
                draw_text("Java", &self.fmt_small, rect(430.0, 186.0, 90.0, 20.0), colors::TEXT_MUTED, 1.0);
                draw_text("JRE 8", &self.fmt_body_bold, rect(430.0, 208.0, 90.0, 24.0), colors::TEXT_PRIMARY, 1.0);
            }
        }

        let footer_y = h - 38.0;
        if let Some(div) = make_brush(colors::BORDER, 1.0) {
            unsafe {
                rt.DrawLine(
                    D2D_POINT_2F { x: 0.0, y: footer_y },
                    D2D_POINT_2F { x: w, y: footer_y },
                    &div,
                    1.0,
                    None,
                );
            }
        }
        if let Some(bmp) = &self.logo_grey {
            let dest = rect(18.0, footer_y + 10.0, 18.0, 18.0);
            unsafe {
                rt.DrawBitmap(bmp, Some(&dest), 0.78, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, None);
            }
        }
        draw_text(
            version::APP_VERSION,
            &self.fmt_small,
            rect(42.0, footer_y, 200.0, 38.0),
            colors::TEXT_DIM,
            1.0,
        );
        let right_foot = make_format(
            &self.dwrite,
            "Segoe UI",
            11.5,
            DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_TEXT_ALIGNMENT_TRAILING,
            DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
        );
        draw_text(
            version::FOOTER_DISCLAIMER,
            &right_foot,
            rect(w - 380.0, footer_y, 360.0, 38.0),
            colors::TEXT_DIM,
            1.0,
        );

        if state.hover == Hit::Minimize || state.hover == Hit::Close {
            let (tx, tw, label) = if state.hover == Hit::Minimize {
                (min_x - 18.0, 72.0, "Minimize")
            } else {
                (close_x - 12.0, 56.0, "Close")
            };
            let ty = 64.0;
            let tip_rr = rrect(tx, ty, tw, 28.0, 7.0);
            fill_round(tip_rr, colors::BG_ELEVATED, 1.0);
            stroke_round(tip_rr, colors::BORDER_STRONG, 1.0, 1.0);
            draw_text(label, &self.fmt_tooltip, rect(tx, ty, tw, 28.0), colors::TEXT_PRIMARY, 1.0);
        }

        let res = unsafe { rt.EndDraw(None, None) };
        if res.is_err() {
            self.discard();
        }
    }
}