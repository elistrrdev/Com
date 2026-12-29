#include "launcher/icons.h"

#include "launcher/geometry.h"
#include "shared/image.h"
#include "shared/system.h"

namespace icons {

namespace {

using Microsoft::WRL::ComPtr;

constexpr float TAU = 6.2831855f;
constexpr float DEG = 0.017453292519943295f;

struct Path {
    ComPtr<ID2D1PathGeometry> geo;
    ComPtr<ID2D1GeometrySink> sink;

    explicit Path(ID2D1Factory* d2d) {
        if (FAILED(d2d->CreatePathGeometry(&geo)) || FAILED(geo->Open(&sink))) {
            sink.Reset();
        }
    }
};

D2D1_ARC_SEGMENT arc(D2D1_POINT_2F to, float r, D2D1_ARC_SIZE size) {
    return {to, {r, r}, 0.0f, D2D1_SWEEP_DIRECTION_CLOCKWISE, size};
}

}

void draw_minus(const Canvas& c, ID2D1Brush* b, float cx, float cy) {
    float y = std::floor(cy) + 0.5f;
    c.rt->DrawLine(pt(cx - 5.5f, y), pt(cx + 5.5f, y), b, 1.4f);
}

void draw_close(const Canvas& c, ID2D1Brush* b, float cx, float cy, float r) {
    c.rt->DrawLine(pt(cx - r, cy - r), pt(cx + r, cy + r), b, 1.4f);
    c.rt->DrawLine(pt(cx + r, cy - r), pt(cx - r, cy + r), b, 1.4f);
}

void draw_chevron_down(const Canvas& c, ID2D1Brush* b, float cx, float cy, float r) {
    c.rt->DrawLine(pt(cx - r, cy - r * 0.45f), pt(cx, cy + r * 0.55f), b, 1.8f);
    c.rt->DrawLine(pt(cx, cy + r * 0.55f), pt(cx + r, cy - r * 0.45f), b, 1.8f);
}

void draw_user(const Canvas& c, ID2D1Brush* b, float cx, float cy) {
    c.rt->DrawEllipse(D2D1_ELLIPSE{pt(cx, cy - 3.0f), 3.1f, 3.1f}, b, 1.35f);
    c.rt->DrawRoundedRectangle(D2D1_ROUNDED_RECT{{cx - 5.2f, cy + 1.8f, cx + 5.2f, cy + 6.8f}, 4.5f, 4.5f}, b, 1.35f);
}

void draw_gear(const Canvas& c, ID2D1Brush* b, float cx, float cy, float r) {
    Path path(c.d2d);
    if (!path.sink) {
        return;
    }
    path.sink->SetFillMode(D2D1_FILL_MODE_ALTERNATE);

    float outer_r = r * 1.02f;
    float root_r = r * 0.72f;
    float hole_r = r * 0.31f;
    constexpr int teeth = 8;
    float step = TAU / static_cast<float>(teeth);
    float tip_half = step * 0.16f;
    float base_half = step * 0.25f;

    auto on_circle = [&](float radius, float angle) { return pt(cx + radius * std::cos(angle), cy + radius * std::sin(angle)); };
    for (int i = 0; i < teeth; ++i) {
        float a = static_cast<float>(i) * step;
        D2D1_POINT_2F start = on_circle(root_r, a - base_half);
        if (i == 0) {
            path.sink->BeginFigure(start, D2D1_FIGURE_BEGIN_FILLED);
        } else {
            path.sink->AddLine(start);
        }
        path.sink->AddLine(on_circle(outer_r, a - tip_half));
        path.sink->AddLine(on_circle(outer_r, a + tip_half));
        path.sink->AddLine(on_circle(root_r, a + base_half));
    }
    path.sink->EndFigure(D2D1_FIGURE_END_CLOSED);

    D2D1_POINT_2F hole_start = pt(cx + hole_r, cy);
    path.sink->BeginFigure(hole_start, D2D1_FIGURE_BEGIN_FILLED);
    path.sink->AddArc(arc(pt(cx - hole_r, cy), hole_r, D2D1_ARC_SIZE_SMALL));
    path.sink->AddArc(arc(hole_start, hole_r, D2D1_ARC_SIZE_SMALL));
    path.sink->EndFigure(D2D1_FIGURE_END_CLOSED);

    path.sink->Close();
    c.rt->FillGeometry(path.geo.Get(), b);
}

void draw_cube(const Canvas& c, ID2D1Brush* b, float cx, float cy, float r) {
    D2D1_POINT_2F top = pt(cx, cy - r);
    D2D1_POINT_2F tr = pt(cx + r * 0.88f, cy - r * 0.45f);
    D2D1_POINT_2F br = pt(cx + r * 0.88f, cy + r * 0.45f);
    D2D1_POINT_2F bot = pt(cx, cy + r);
    D2D1_POINT_2F bl = pt(cx - r * 0.88f, cy + r * 0.45f);
    D2D1_POINT_2F tl = pt(cx - r * 0.88f, cy - r * 0.45f);
    D2D1_POINT_2F mid = pt(cx, cy);
    c.rt->DrawLine(top, tr, b, 1.3f);
    c.rt->DrawLine(tr, br, b, 1.3f);
    c.rt->DrawLine(br, bot, b, 1.3f);
    c.rt->DrawLine(bot, bl, b, 1.3f);
    c.rt->DrawLine(bl, tl, b, 1.3f);
    c.rt->DrawLine(tl, top, b, 1.3f);
    c.rt->DrawLine(tl, mid, b, 1.2f);
    c.rt->DrawLine(tr, mid, b, 1.2f);
    c.rt->DrawLine(mid, bot, b, 1.2f);
}

void draw_check(const Canvas& c, ID2D1Brush* b, float cx, float cy, float r) {
    c.rt->DrawLine(pt(cx - r * 0.65f, cy + r * 0.05f), pt(cx - r * 0.15f, cy + r * 0.55f), b, 1.9f);
    c.rt->DrawLine(pt(cx - r * 0.15f, cy + r * 0.55f), pt(cx + r * 0.72f, cy - r * 0.5f), b, 1.9f);
}

void draw_refresh(const Canvas& c, ID2D1Brush* b, float cx, float cy, float r) {
    Path ring(c.d2d);
    Path head(c.d2d);
    if (!ring.sink || !head.sink) {
        return;
    }
    auto at = [&](float x, float y) { return pt(cx + (x - 0.1f) * r, cy + y * r); };
    D2D1_POINT_2F tip = at(1.22f, -0.22f);
    ring.sink->BeginFigure(at(0.94f, 0.34f), D2D1_FIGURE_BEGIN_HOLLOW);
    ring.sink->AddArc(arc(at(0.71f, -0.7f), r, D2D1_ARC_SIZE_LARGE));
    ring.sink->AddLine(tip);
    ring.sink->EndFigure(D2D1_FIGURE_END_OPEN);
    ring.sink->Close();
    head.sink->BeginFigure(at(1.22f, -0.95f), D2D1_FIGURE_BEGIN_HOLLOW);
    head.sink->AddLine(tip);
    head.sink->AddLine(at(0.49f, -0.22f));
    head.sink->EndFigure(D2D1_FIGURE_END_OPEN);
    head.sink->Close();
    c.rt->DrawGeometry(ring.geo.Get(), b, 1.5f);
    c.rt->DrawGeometry(head.geo.Get(), b, 1.5f);
}

void draw_edit(const Canvas& c, ID2D1Brush* b, float cx, float cy, float r) {
    Path path(c.d2d);
    if (!path.sink) {
        return;
    }
    const D2D1_POINT_2F points[] = {
        pt(cx - r * 0.45f, cy + r),
        pt(cx - r, cy + r),
        pt(cx - r, cy + r * 0.45f),
        pt(cx + r * 0.45f, cy - r),
        pt(cx + r, cy - r * 0.45f),
    };
    path.sink->BeginFigure(points[0], D2D1_FIGURE_BEGIN_HOLLOW);
    path.sink->AddLines(points + 1, static_cast<UINT32>(std::size(points) - 1));
    path.sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    path.sink->Close();
    c.rt->DrawGeometry(path.geo.Get(), b, 1.4f);
    c.rt->DrawLine(pt(cx + r * 0.1f, cy - r * 0.65f), pt(cx + r * 0.65f, cy - r * 0.1f), b, 1.4f);
}

void draw_play(const Canvas& c, ID2D1Brush* b, float cx, float cy, float r) {
    Path path(c.d2d);
    if (!path.sink) {
        return;
    }
    path.sink->BeginFigure(pt(cx - r * 0.55f, cy - r * 0.75f), D2D1_FIGURE_BEGIN_FILLED);
    path.sink->AddLine(pt(cx + r * 0.75f, cy));
    path.sink->AddLine(pt(cx - r * 0.55f, cy + r * 0.75f));
    path.sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    path.sink->Close();
    c.rt->FillGeometry(path.geo.Get(), b);
}

void draw_folder(const Canvas& c, ID2D1Brush* b, float x, float y, float w, float h) {
    c.rt->DrawRoundedRectangle(D2D1_ROUNDED_RECT{{x, y + h * 0.22f, x + w, y + h}, 1.5f, 1.5f}, b, 1.25f);
    c.rt->DrawLine(pt(x + 1.0f, y + h * 0.22f), pt(x + w * 0.42f, y + h * 0.22f), b, 1.25f);
    c.rt->DrawLine(pt(x + 1.0f, y + h * 0.08f), pt(x + w * 0.34f, y + h * 0.08f), b, 1.25f);
    c.rt->DrawLine(pt(x + 1.0f, y + h * 0.08f), pt(x + 1.0f, y + h * 0.28f), b, 1.25f);
}

void draw_ms_logo(const Canvas& c, float x, float y, float size) {
    float gap = 1.5f;
    float sq = (size - gap) * 0.5f;
    const std::pair<D2D1_POINT_2F, D2D1_COLOR_F> squares[] = {
        {pt(x, y), {0.95f, 0.31f, 0.13f, 1.0f}},
        {pt(x + sq + gap, y), {0.49f, 0.73f, 0.0f, 1.0f}},
        {pt(x, y + sq + gap), {0.0f, 0.64f, 0.94f, 1.0f}},
        {pt(x + sq + gap, y + sq + gap), {1.0f, 0.73f, 0.0f, 1.0f}},
    };
    for (const auto& [at, color] : squares) {
        ComPtr<ID2D1SolidColorBrush> b;
        if (SUCCEEDED(c.rt->CreateSolidColorBrush(color, &b))) {
            c.rt->FillRectangle(rect(at.x, at.y, sq, sq), b.Get());
        }
    }
}

void draw_copy(const Canvas& c, ID2D1Brush* b, float x, float y) {
    c.rt->DrawRoundedRectangle(D2D1_ROUNDED_RECT{{x + 3.0f, y, x + 12.0f, y + 10.0f}, 1.5f, 1.5f}, b, 1.2f);
    c.rt->DrawRoundedRectangle(D2D1_ROUNDED_RECT{{x, y + 3.0f, x + 9.0f, y + 13.0f}, 1.5f, 1.5f}, b, 1.2f);
}

HICON create_from_png(int resource_id, uint32_t size) {
    auto bgra = decode_png_bgra_sized(load_resource(resource_id), size, size);
    if (!bgra) {
        return nullptr;
    }
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = static_cast<LONG>(size);
    bi.bmiHeader.biHeight = -static_cast<LONG>(size);
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HDC dc = GetDC(nullptr);
    HBITMAP color_bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, dc);
    if (!color_bmp || !bits) {
        return nullptr;
    }
    memcpy(bits, bgra->data(), bgra->size());
    Bytes mask_bytes((size + 15) / 16 * 2 * size);
    HBITMAP mask_bmp = CreateBitmap(static_cast<int>(size), static_cast<int>(size), 1, 1, mask_bytes.data());
    ICONINFO info{TRUE, 0, 0, mask_bmp, color_bmp};
    HICON icon = CreateIconIndirect(&info);
    DeleteObject(color_bmp);
    DeleteObject(mask_bmp);
    return icon;
}

}