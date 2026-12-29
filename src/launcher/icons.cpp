#include "launcher/icons.h"

#include "shared/image.h"
#include "shared/system.h"

using Microsoft::WRL::ComPtr;

namespace {

constexpr float GRID = 24.0f;

struct Shape {
    Icon icon;
    const char* path;
};

constexpr Shape SHAPES[] = {
    {Icon::Minimize, "M5 12h14"},
    {Icon::Close, "M6 6l12 12M18 6L6 18"},
    {Icon::Check, "M4 12.5l5.5 5.5L20 7"},
    {Icon::Plus, "M12 5v14M5 12h14"},
    {Icon::Refresh, "M20 15a8.5 8.5 0 1 1-2-8.5L22 10.5M22 4v6.5h-6.5"},
    {Icon::Edit, "M4 20v-4L16 4l4 4L8 20zM13.5 6.5l4 4"},
    {Icon::Folder, "M3 19V5h6l2 3h10v11z"},
    {Icon::Game, "M12 3l8 4.5v9L12 21l-8-4.5v-9zM4 7.5l8 4.5 8-4.5M12 12v9"},
    {Icon::Window, "M3 5h18v14H3zM3 9.5h18"},
    {Icon::Info, "M3 12a9 9 0 1 1 18 0a9 9 0 1 1-18 0zM12 11v5.5M12 7.5v.1"},
    {Icon::User, "M8 8a4 4 0 1 1 8 0a4 4 0 1 1-8 0zM4 20c1-4.5 4-6 8-6s7 1.5 8 6"},
    {Icon::Copy, "M9 9h11v11H9zM5 15H4V4h11v1"},
    {Icon::Play, "M6 3.5v17l15-8.5z"},
};

class PathWriter {
public:
    PathWriter(std::string_view path, ID2D1GeometrySink* sink, D2D1_FIGURE_BEGIN fill) : rest_(path), sink_(sink), fill_(fill) {}

    void run() {
        char command = 0;
        while (skip_gaps()) {
            char c = rest_.front();
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) {
                command = c;
                rest_.remove_prefix(1);
            }
            segment(command);
        }
        end(D2D1_FIGURE_END_OPEN);
    }

private:
    bool skip_gaps() {
        while (!rest_.empty() && (rest_.front() == ' ' || rest_.front() == ',')) {
            rest_.remove_prefix(1);
        }
        return !rest_.empty();
    }

    float number() {
        skip_gaps();
        float out = 0.0f;
        auto [end, error] = std::from_chars(rest_.data(), rest_.data() + rest_.size(), out);
        rest_.remove_prefix(error == std::errc() ? static_cast<size_t>(end - rest_.data()) : rest_.size());
        return out;
    }

    D2D1_POINT_2F point(bool relative) {
        float x = number();
        float y = number();
        return relative ? D2D1_POINT_2F{at_.x + x, at_.y + y} : D2D1_POINT_2F{x, y};
    }

    void line_to(D2D1_POINT_2F to) {
        sink_->AddLine(to);
        at_ = to;
    }

    void end(D2D1_FIGURE_END how) {
        if (open_) {
            sink_->EndFigure(how);
            open_ = false;
        }
    }

    void curve(D2D1_POINT_2F first, bool relative) {
        D2D1_POINT_2F second = point(relative);
        D2D1_POINT_2F to = point(relative);
        sink_->AddBezier({first, second, to});
        control_ = second;
        at_ = to;
    }

    void segment(char command) {
        bool relative = command >= 'a';
        switch (command) {
        case 'M':
        case 'm':
            end(D2D1_FIGURE_END_OPEN);
            at_ = point(relative);
            sink_->BeginFigure(at_, fill_);
            open_ = true;
            break;
        case 'L':
        case 'l':
            line_to(point(relative));
            break;
        case 'H':
        case 'h':
            line_to({number() + (relative ? at_.x : 0.0f), at_.y});
            break;
        case 'V':
        case 'v':
            line_to({at_.x, number() + (relative ? at_.y : 0.0f)});
            break;
        case 'c':
            curve(point(relative), relative);
            break;
        case 's':
            curve({at_.x * 2.0f - control_.x, at_.y * 2.0f - control_.y}, relative);
            break;
        case 'a': {
            float rx = number();
            float ry = number();
            float angle = number();
            bool large = number() != 0.0f;
            bool clockwise = number() != 0.0f;
            at_ = point(relative);
            sink_->AddArc({at_, {rx, ry}, angle, clockwise ? D2D1_SWEEP_DIRECTION_CLOCKWISE : D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE, large ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL});
            break;
        }
        case 'z':
            end(D2D1_FIGURE_END_CLOSED);
            break;
        default:
            rest_ = {};
            break;
        }
    }

    std::string_view rest_;
    ID2D1GeometrySink* sink_;
    D2D1_FIGURE_BEGIN fill_;
    D2D1_POINT_2F at_{};
    D2D1_POINT_2F control_{};
    bool open_ = false;
};

}

HRESULT IconSet::init(ID2D1Factory* d2d) {
    D2D1_STROKE_STYLE_PROPERTIES style{D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND, 10.0f, D2D1_DASH_STYLE_SOLID, 0.0f};
    HRESULT hr = d2d->CreateStrokeStyle(style, nullptr, 0, &round_);
    for (const Shape& shape : SHAPES) {
        auto& geometry = shapes_[static_cast<size_t>(shape.icon)];
        ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(hr) || FAILED(hr = d2d->CreatePathGeometry(&geometry)) || FAILED(hr = geometry->Open(&sink))) {
            return hr;
        }
        PathWriter(shape.path, sink.Get(), shape.icon == Icon::Play ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW).run();
        hr = sink->Close();
    }
    return hr;
}

void IconSet::draw(ID2D1RenderTarget* rt, Icon icon, ID2D1Brush* brush, float x, float y, float size, float line) const {
    ID2D1PathGeometry* shape = shapes_[static_cast<size_t>(icon)].Get();
    D2D1_MATRIX_3X2_F before;
    rt->GetTransform(&before);
    float scale = size / GRID;
    rt->SetTransform(D2D1::Matrix3x2F(scale, 0.0f, 0.0f, scale, x, y) * *D2D1::Matrix3x2F::ReinterpretBaseType(&before));
    if (icon == Icon::Play) {
        rt->FillGeometry(shape, brush);
    } else {
        rt->DrawGeometry(shape, brush, line / scale, round_.Get());
    }
    rt->SetTransform(before);
}

HICON icon_from_png(int resource_id, uint32_t size) {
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