use com_shared::image_scale;
use windows::Win32::Foundation::HWND;
use windows::Win32::Graphics::Direct2D::Common::{D2D1_COLOR_F, D2D_POINT_2F, D2D_RECT_F};
use windows::Win32::Graphics::Direct2D::{
    ID2D1Factory, ID2D1HwndRenderTarget, ID2D1SolidColorBrush, D2D1_ELLIPSE, D2D1_ROUNDED_RECT,
};
use windows::Win32::Graphics::Gdi::{
    CreateBitmap, CreateDIBSection, DeleteObject, GetDC, ReleaseDC, BITMAPINFO, BITMAPINFOHEADER,
    BI_RGB, DIB_RGB_COLORS,
};
use windows::Win32::UI::WindowsAndMessaging::{CreateIconIndirect, HICON, ICONINFO};

pub fn create_hicon_from_png(png_bytes: &[u8], size: u32) -> HICON {
    let Some(bgra) = image_scale::decode_png_bgra_sized(png_bytes, size, size) else {
        return HICON::default();
    };
    let bi = BITMAPINFO {
        bmiHeader: BITMAPINFOHEADER {
            biSize: std::mem::size_of::<BITMAPINFOHEADER>() as u32,
            biWidth: size as i32,
            biHeight: -(size as i32),
            biPlanes: 1,
            biBitCount: 32,
            biCompression: BI_RGB.0,
            ..Default::default()
        },
        ..Default::default()
    };
    let mut bits = std::ptr::null_mut();
    unsafe {
        let dc = GetDC(HWND::default());
        let Ok(color_bmp) = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &mut bits, None, 0) else {
            ReleaseDC(HWND::default(), dc);
            return HICON::default();
        };
        ReleaseDC(HWND::default(), dc);
        if bits.is_null() {
            let _ = DeleteObject(color_bmp);
            return HICON::default();
        }
        std::ptr::copy_nonoverlapping(bgra.as_ptr(), bits as *mut u8, bgra.len());
        let mask_bytes = vec![0u8; (((size + 15) / 16) * 2 * size) as usize];
        let mask_bmp = CreateBitmap(size as i32, size as i32, 1, 1, Some(mask_bytes.as_ptr() as *const _));
        let info = ICONINFO {
            fIcon: true.into(),
            xHotspot: 0,
            yHotspot: 0,
            hbmMask: mask_bmp,
            hbmColor: color_bmp,
        };
        let icon = CreateIconIndirect(&info).unwrap_or_default();
        let _ = DeleteObject(color_bmp);
        let _ = DeleteObject(mask_bmp);
        icon
    }
}

fn pt(x: f32, y: f32) -> D2D_POINT_2F {
    D2D_POINT_2F { x, y }
}

pub fn draw_minus(rt: &ID2D1HwndRenderTarget, b: &ID2D1SolidColorBrush, cx: f32, cy: f32) {
    let y = cy.floor() + 0.5;
    unsafe {
        rt.DrawLine(pt(cx - 5.5, y), pt(cx + 5.5, y), b, 1.4, None);
    }
}

pub fn draw_close(rt: &ID2D1HwndRenderTarget, b: &ID2D1SolidColorBrush, cx: f32, cy: f32, r: f32) {
    unsafe {
        rt.DrawLine(pt(cx - r, cy - r), pt(cx + r, cy + r), b, 1.4, None);
        rt.DrawLine(pt(cx + r, cy - r), pt(cx - r, cy + r), b, 1.4, None);
    }
}

pub fn draw_chevron_down(rt: &ID2D1HwndRenderTarget, b: &ID2D1SolidColorBrush, cx: f32, cy: f32, r: f32) {
    unsafe {
        rt.DrawLine(pt(cx - r, cy - r * 0.45), pt(cx, cy + r * 0.55), b, 1.8, None);
        rt.DrawLine(pt(cx, cy + r * 0.55), pt(cx + r, cy - r * 0.45), b, 1.8, None);
    }
}

pub fn draw_user(rt: &ID2D1HwndRenderTarget, b: &ID2D1SolidColorBrush, cx: f32, cy: f32) {
    unsafe {
        rt.DrawEllipse(&D2D1_ELLIPSE { point: pt(cx, cy - 3.0), radiusX: 3.1, radiusY: 3.1 }, b, 1.35, None);
        rt.DrawRoundedRectangle(
            &D2D1_ROUNDED_RECT {
                rect: D2D_RECT_F { left: cx - 5.2, top: cy + 1.8, right: cx + 5.2, bottom: cy + 6.8 },
                radiusX: 4.5,
                radiusY: 4.5,
            },
            b,
            1.35,
            None,
        );
    }
}

pub fn draw_gear(rt: &ID2D1HwndRenderTarget, b: &ID2D1SolidColorBrush, cx: f32, cy: f32, r: f32) {
    use windows::core::Interface;
    use windows::Win32::Graphics::Direct2D::Common::{D2D1_FIGURE_BEGIN_FILLED, D2D1_FIGURE_END_CLOSED, D2D1_FILL_MODE_ALTERNATE, D2D_SIZE_F};
    use windows::Win32::Graphics::Direct2D::{D2D1_ARC_SEGMENT, D2D1_ARC_SIZE_SMALL, D2D1_SWEEP_DIRECTION_CLOCKWISE};
    unsafe {
        let Ok(factory_raw) = rt.GetFactory() else { return };
        let Ok(d2d) = factory_raw.cast::<ID2D1Factory>() else { return };
        let Ok(geo) = d2d.CreatePathGeometry() else { return };
        let Ok(sink) = geo.Open() else { return };
        sink.SetFillMode(D2D1_FILL_MODE_ALTERNATE);

        let outer_r = r * 1.02;
        let root_r = r * 0.72;
        let hole_r = r * 0.31;
        let teeth = 8;
        let step = std::f32::consts::TAU / (teeth as f32);
        let tip_half = step * 0.16;
        let base_half = step * 0.25;

        for i in 0..teeth {
            let a = (i as f32) * step;
            let p0 = pt(cx + root_r * (a - base_half).cos(), cy + root_r * (a - base_half).sin());
            let p1 = pt(cx + outer_r * (a - tip_half).cos(), cy + outer_r * (a - tip_half).sin());
            let p2 = pt(cx + outer_r * (a + tip_half).cos(), cy + outer_r * (a + tip_half).sin());
            let p3 = pt(cx + root_r * (a + base_half).cos(), cy + root_r * (a + base_half).sin());
            if i == 0 {
                sink.BeginFigure(p0, D2D1_FIGURE_BEGIN_FILLED);
            } else {
                sink.AddLine(p0);
            }
            sink.AddLine(p1);
            sink.AddLine(p2);
            sink.AddLine(p3);
        }
        sink.EndFigure(D2D1_FIGURE_END_CLOSED);

        let h_start = pt(cx + hole_r, cy);
        let h_mid = pt(cx - hole_r, cy);
        sink.BeginFigure(h_start, D2D1_FIGURE_BEGIN_FILLED);
        sink.AddArc(&D2D1_ARC_SEGMENT {
            point: h_mid,
            size: D2D_SIZE_F { width: hole_r, height: hole_r },
            rotationAngle: 0.0,
            sweepDirection: D2D1_SWEEP_DIRECTION_CLOCKWISE,
            arcSize: D2D1_ARC_SIZE_SMALL,
        });
        sink.AddArc(&D2D1_ARC_SEGMENT {
            point: h_start,
            size: D2D_SIZE_F { width: hole_r, height: hole_r },
            rotationAngle: 0.0,
            sweepDirection: D2D1_SWEEP_DIRECTION_CLOCKWISE,
            arcSize: D2D1_ARC_SIZE_SMALL,
        });
        sink.EndFigure(D2D1_FIGURE_END_CLOSED);

        let _ = sink.Close();
        rt.FillGeometry(&geo, b, None);
    }
}

pub fn draw_cube(rt: &ID2D1HwndRenderTarget, b: &ID2D1SolidColorBrush, cx: f32, cy: f32, r: f32) {
    let top = pt(cx, cy - r);
    let tr = pt(cx + r * 0.88, cy - r * 0.45);
    let br = pt(cx + r * 0.88, cy + r * 0.45);
    let bot = pt(cx, cy + r);
    let bl = pt(cx - r * 0.88, cy + r * 0.45);
    let tl = pt(cx - r * 0.88, cy - r * 0.45);
    let mid = pt(cx, cy);
    unsafe {
        rt.DrawLine(top, tr, b, 1.3, None);
        rt.DrawLine(tr, br, b, 1.3, None);
        rt.DrawLine(br, bot, b, 1.3, None);
        rt.DrawLine(bot, bl, b, 1.3, None);
        rt.DrawLine(bl, tl, b, 1.3, None);
        rt.DrawLine(tl, top, b, 1.3, None);
        rt.DrawLine(tl, mid, b, 1.2, None);
        rt.DrawLine(tr, mid, b, 1.2, None);
        rt.DrawLine(mid, bot, b, 1.2, None);
    }
}

pub fn draw_check(rt: &ID2D1HwndRenderTarget, b: &ID2D1SolidColorBrush, cx: f32, cy: f32, r: f32) {
    unsafe {
        rt.DrawLine(pt(cx - r * 0.65, cy + r * 0.05), pt(cx - r * 0.15, cy + r * 0.55), b, 1.9, None);
        rt.DrawLine(pt(cx - r * 0.15, cy + r * 0.55), pt(cx + r * 0.72, cy - r * 0.5), b, 1.9, None);
    }
}

pub fn draw_refresh(rt: &ID2D1HwndRenderTarget, d2d: &ID2D1Factory, b: &ID2D1SolidColorBrush, cx: f32, cy: f32, r: f32) {
    unsafe {
        let Ok(geo) = d2d.CreatePathGeometry() else { return };
        let Ok(sink) = geo.Open() else { return };
        let a0 = -35.0f32.to_radians();
        let a1 = 245.0f32.to_radians();
        let start = pt(cx + r * a0.cos(), cy + r * a0.sin());
        let end = pt(cx + r * a1.cos(), cy + r * a1.sin());
        sink.BeginFigure(start, windows::Win32::Graphics::Direct2D::Common::D2D1_FIGURE_BEGIN_HOLLOW);
        sink.AddArc(&windows::Win32::Graphics::Direct2D::D2D1_ARC_SEGMENT {
            point: end,
            size: windows::Win32::Graphics::Direct2D::Common::D2D_SIZE_F { width: r, height: r },
            rotationAngle: 0.0,
            sweepDirection: windows::Win32::Graphics::Direct2D::D2D1_SWEEP_DIRECTION_CLOCKWISE,
            arcSize: windows::Win32::Graphics::Direct2D::D2D1_ARC_SIZE_LARGE,
        });
        sink.EndFigure(windows::Win32::Graphics::Direct2D::Common::D2D1_FIGURE_END_OPEN);
        let _ = sink.Close();
        rt.DrawGeometry(&geo, b, 1.5, None);
        let ax = start.x;
        let ay = start.y;
        rt.DrawLine(pt(ax - 3.6, ay - 0.6), pt(ax + 0.5, ay + 0.5), b, 1.5, None);
        rt.DrawLine(pt(ax - 0.2, ay - 4.0), pt(ax + 0.5, ay + 0.5), b, 1.5, None);
    }
}

pub fn draw_play(rt: &ID2D1HwndRenderTarget, d2d: &ID2D1Factory, b: &ID2D1SolidColorBrush, cx: f32, cy: f32, r: f32) {
    unsafe {
        let Ok(geo) = d2d.CreatePathGeometry() else { return };
        let Ok(sink) = geo.Open() else { return };
        sink.BeginFigure(pt(cx - r * 0.55, cy - r * 0.75), windows::Win32::Graphics::Direct2D::Common::D2D1_FIGURE_BEGIN_FILLED);
        sink.AddLine(pt(cx + r * 0.75, cy));
        sink.AddLine(pt(cx - r * 0.55, cy + r * 0.75));
        sink.EndFigure(windows::Win32::Graphics::Direct2D::Common::D2D1_FIGURE_END_CLOSED);
        let _ = sink.Close();
        rt.FillGeometry(&geo, b, None);
    }
}

pub fn draw_folder(rt: &ID2D1HwndRenderTarget, b: &ID2D1SolidColorBrush, x: f32, y: f32, w: f32, h: f32) {
    unsafe {
        rt.DrawRoundedRectangle(
            &D2D1_ROUNDED_RECT {
                rect: D2D_RECT_F { left: x, top: y + h * 0.22, right: x + w, bottom: y + h },
                radiusX: 1.5,
                radiusY: 1.5,
            },
            b,
            1.25,
            None,
        );
        rt.DrawLine(pt(x + 1.0, y + h * 0.22), pt(x + w * 0.42, y + h * 0.22), b, 1.25, None);
        rt.DrawLine(pt(x + 1.0, y + h * 0.08), pt(x + w * 0.34, y + h * 0.08), b, 1.25, None);
        rt.DrawLine(pt(x + 1.0, y + h * 0.08), pt(x + 1.0, y + h * 0.28), b, 1.25, None);
    }
}

pub fn draw_ms_logo(rt: &ID2D1HwndRenderTarget, x: f32, y: f32, size: f32) {
    let gap = 1.5;
    let sq = (size - gap) * 0.5;
    let colors = [
        (x, y, D2D1_COLOR_F { r: 0.95, g: 0.31, b: 0.13, a: 1.0 }),
        (x + sq + gap, y, D2D1_COLOR_F { r: 0.49, g: 0.73, b: 0.0, a: 1.0 }),
        (x, y + sq + gap, D2D1_COLOR_F { r: 0.0, g: 0.64, b: 0.94, a: 1.0 }),
        (x + sq + gap, y + sq + gap, D2D1_COLOR_F { r: 1.0, g: 0.73, b: 0.0, a: 1.0 }),
    ];
    for (cx, cy, col) in colors {
        if let Ok(b) = unsafe { rt.CreateSolidColorBrush(&col, None) } {
            unsafe {
                rt.FillRectangle(
                    &D2D_RECT_F { left: cx, top: cy, right: cx + sq, bottom: cy + sq },
                    &b,
                );
            }
        }
    }
}

pub fn draw_copy(rt: &ID2D1HwndRenderTarget, b: &ID2D1SolidColorBrush, x: f32, y: f32) {
    unsafe {
        rt.DrawRoundedRectangle(
            &D2D1_ROUNDED_RECT {
                rect: D2D_RECT_F { left: x + 3.0, top: y, right: x + 12.0, bottom: y + 10.0 },
                radiusX: 1.5,
                radiusY: 1.5,
            },
            b,
            1.2,
            None,
        );
        rt.DrawRoundedRectangle(
            &D2D1_ROUNDED_RECT {
                rect: D2D_RECT_F { left: x, top: y + 3.0, right: x + 9.0, bottom: y + 13.0 },
                radiusX: 1.5,
                radiusY: 1.5,
            },
            b,
            1.2,
            None,
        );
    }
}

pub fn draw_reset_arrow(rt: &ID2D1HwndRenderTarget, d2d: &ID2D1Factory, b: &ID2D1SolidColorBrush, cx: f32, cy: f32, r: f32) {
    draw_refresh(rt, d2d, b, cx, cy, r);
}