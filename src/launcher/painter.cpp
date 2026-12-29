#include "launcher/painter.h"

#include "shared/image.h"

using Microsoft::WRL::ComPtr;

namespace {

constexpr D2D1_POINT_2F PAGE_WAY = {36.0f, 0.0f};
constexpr D2D1_POINT_2F MENU_WAY = {0.0f, -10.0f};
constexpr D2D1_POINT_2F MODAL_WAY = {0.0f, 14.0f};
constexpr D2D1_POINT_2F TOAST_WAY = {28.0f, 0.0f};

}

D2D1_RECT_F mix(const D2D1_RECT_F& from, const D2D1_RECT_F& to, float part) {
    return {mix(from.left, to.left, part), mix(from.top, to.top, part), mix(from.right, to.right, part), mix(from.bottom, to.bottom, part)};
}

uint32_t mix_color(uint32_t from, uint32_t to, float part) {
    uint32_t out = 0;
    for (int shift = 0; shift <= 16; shift += 8) {
        float channel = mix(static_cast<float>((from >> shift) & 0xff), static_cast<float>((to >> shift) & 0xff), part);
        out |= static_cast<uint32_t>(std::round(channel)) << shift;
    }
    return out;
}

void Painter::moved(D2D1_POINT_2F by, float alpha, void (Painter::*draw)()) {
    D2D1_MATRIX_3X2_F before;
    rt_->GetTransform(&before);
    float alpha_before = alpha_;
    alpha_ *= alpha;
    rt_->SetTransform(D2D1::Matrix3x2F::Translation(snap(by.x), snap(by.y)) * *D2D1::Matrix3x2F::ReinterpretBaseType(&before));
    (this->*draw)();
    rt_->SetTransform(before);
    alpha_ = alpha_before;
}

void Painter::transition(Motion::Part part, bool visible, D2D1_POINT_2F way, void (Painter::*draw)()) {
    Motion::View view = motion_ ? motion_->view(part) : Motion::View{};
    if (view.old) {
        float away = view.out_side * (1.0f - view.out);
        Painter old(rt_, brush_, fonts_, icons_, bitmaps_, *view.old, nullptr, at_.w(), at_.h(), scale_);
        old.moved(pt(way.x * away, way.y * away), alpha_ * view.out * view.out, draw);
    }
    if (visible) {
        float away = view.in_side * (1.0f - view.in);
        moved(pt(way.x * away, way.y * away), view.in * view.in, draw);
    }
}

ID2D1SolidColorBrush* Painter::brush(uint32_t hex, float a) {
    brush_->SetColor(to_color(hex, a * alpha_));
    return brush_;
}

void Painter::fill(const D2D1_RECT_F& r, float radius, uint32_t hex, float a) {
    rt_->FillRoundedRectangle({snap(r), radius, radius}, brush(hex, a));
}

void Painter::outline(const D2D1_RECT_F& r, float radius, uint32_t hex, float a) {
    D2D1_RECT_F at = snap(r);
    float half = line_ * 0.5f;
    rt_->DrawRoundedRectangle({{at.left + half, at.top + half, at.right - half, at.bottom - half}, radius - half, radius - half}, brush(hex, a), line_);
}

void Painter::split_line(float x, float y, float w) {
    float top = snap(y);
    rt_->FillRectangle({snap(x), top, snap(x + w), top + line_}, brush(colors::WHITE, colors::SPLIT_ALPHA));
}

void Painter::glass(const D2D1_RECT_F& r, float radius, bool hover) {
    fill(r, radius, hover ? colors::GLASS_HOVER : colors::GLASS, hover ? colors::GLASS_HOVER_ALPHA : colors::GLASS_ALPHA);
}

void Painter::popup(const D2D1_RECT_F& r) {
    fill(r, RADIUS, colors::POPUP, colors::POPUP_ALPHA);
    outline(r, RADIUS, colors::LINE);
}

void Painter::bitmap(ID2D1Bitmap* image, const D2D1_RECT_F& r, float radius, D2D1_BITMAP_INTERPOLATION_MODE mode) {
    D2D1_RECT_F at = snap(r);
    D2D1_SIZE_F size = image->GetSize();
    D2D1_BITMAP_BRUSH_PROPERTIES tile{D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP, mode};
    D2D1_BRUSH_PROPERTIES place{alpha_, D2D1::Matrix3x2F(width_of(at) / size.width, 0.0f, 0.0f, height_of(at) / size.height, at.left, at.top)};
    ComPtr<ID2D1BitmapBrush> paint;
    if (SUCCEEDED(rt_->CreateBitmapBrush(image, tile, place, &paint))) {
        rt_->FillRoundedRectangle({at, radius, radius}, paint.Get());
    }
}

void Painter::logo(ID2D1Bitmap* image, float x, float y, float w) {
    if (!image) {
        return;
    }
    float unit = w / LOGO_W;
    float left = snap(x - LOGO_X * unit);
    float top = snap(y - LOGO_Y * unit);
    D2D1_SIZE_F size = image->GetSize();
    rt_->DrawBitmap(image, rect(left, top, size.width, size.height), alpha_, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
}

void Painter::text(std::string_view s, Font font, const D2D1_RECT_F& r, uint32_t hex, DWRITE_TEXT_ALIGNMENT align, bool wrap, float a) {
    float slack = align == ALIGN_LEFT ? 1.0f : 0.0f;
    auto layout = fonts_.layout(font, s, width_of(r) + slack, height_of(r), wrap);
    if (layout) {
        layout->SetTextAlignment(align);
        rt_->DrawTextLayout(pt(r.left, r.top), layout.Get(), brush(hex, a));
    }
}

void Painter::icon(Icon id, float cx, float cy, float size, uint32_t hex, float a, float line) {
    icons_.draw(rt_, id, brush(hex, a), cx - size * 0.5f, cy - size * 0.5f, size, line);
}

void Painter::arrow_down(float cx, float cy, float size, uint32_t hex, float a, float line) {
    int half = std::max(static_cast<int>(std::round(size * 7.0f / 24.0f * scale_)), 2);
    int tip_x = static_cast<int>(std::floor(cx * scale_));
    int tip_y = static_cast<int>(std::floor(cy * scale_ + static_cast<float>(half) * 0.5f));
    float radius = line * scale_ * 0.5f;
    int reach = static_cast<int>(std::ceil(radius));
    for (int y = -half - reach; y <= reach; ++y) {
        for (int x = -half - reach; x <= half + reach; ++x) {
            float px = static_cast<float>(std::abs(x));
            float py = static_cast<float>(-y);
            float along = std::clamp((px + py) * 0.5f, 0.0f, static_cast<float>(half));
            float cover = std::clamp(radius + 0.5f - std::hypot(px - along, py - along), 0.0f, 1.0f);
            if (cover > 0.0f) {
                float left = static_cast<float>(tip_x + x);
                float top = static_cast<float>(tip_y + y);
                rt_->FillRectangle({left / scale_, top / scale_, (left + 1.0f) / scale_, (top + 1.0f) / scale_}, brush(hex, a * cover));
            }
        }
    }
}

void Painter::icon_button(Icon id, const D2D1_RECT_F& r, float size, bool hover) {
    if (hover) {
        fill(r, BUTTON_RADIUS, colors::WHITE, colors::HOVER_ALPHA);
    }
    icon(id, mid_x(r), mid_y(r), size, hover ? colors::WHITE : colors::SOFT);
}

void Painter::button(const D2D1_RECT_F& r, std::string_view label, const ButtonStyle& style, bool hover) {
    fill(r, BUTTON_RADIUS, hover ? style.hover : style.fill);
    text(label, style.font, r, style.text, ALIGN_CENTER);
}

void Painter::toggle(const D2D1_RECT_F& r, bool on, bool hover, Hit::Kind key) {
    D2D1_RECT_F at = snap(r);
    float h = height_of(at);
    float part = follow(key, on ? 1.0f : 0.0f);
    fill(at, h * 0.5f, mix_color(hover ? 0x475168 : colors::LINE, hover ? colors::PRIMARY_HOVER : colors::PRIMARY, part));
    float x = mix(at.left + 11.0f, at.right - 11.0f, part);
    rt_->FillEllipse({pt(x, at.top + h * 0.5f), 8.0f, 8.0f}, brush(colors::WHITE));
}

void Painter::input(const D2D1_RECT_F& r, const std::string& value, std::string_view placeholder, TextField field, std::string_view unit) {
    bool focused = state_.focused_field == field;
    fill(r, BUTTON_RADIUS, colors::FIELD);
    outline(r, BUTTON_RADIUS, focused ? colors::PRIMARY : hovered({Hit::Field, static_cast<size_t>(field)}) ? 0x4d576d : colors::LINE);
    D2D1_RECT_F inner = {r.left + 13.0f, r.top, r.right - 13.0f, r.bottom};
    if (value.empty() && !focused) {
        text(placeholder, Font::Light, inner, colors::DIM);
        return;
    }
    std::string shown = value + (focused ? "|" : "") + std::string(unit);
    float over = std::max(fonts_.width(Font::Light, shown) - width_of(inner), 0.0f);
    if (over == 0.0f || !focused) {
        text(shown, Font::Light, inner, colors::TEXT);
        return;
    }
    clip(inner);
    text(shown, Font::Light, {inner.left - over, inner.top, inner.right, inner.bottom}, colors::TEXT);
    unclip();
}

void Painter::head(const std::string& uuid, float x, float y, uint32_t fallback) {
    auto it = bitmaps_.avatars.find(uuid);
    if (it != bitmaps_.avatars.end()) {
        bitmap(it->second.Get(), rect(x, y, HEAD_SIZE, HEAD_SIZE), 3.0f, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
    } else {
        icon(Icon::User, x + HEAD_SIZE * 0.5f, y + HEAD_SIZE * 0.5f, 18.0f, fallback);
    }
}

void Painter::scrollbar(const D2D1_RECT_F& view, float x, float scroll, float max_scroll) {
    if (max_scroll <= 0.0f) {
        return;
    }
    float view_h = height_of(view);
    float track = view_h - 16.0f;
    float bar = std::max(track * view_h / (view_h + max_scroll), 36.0f);
    float top = view.top + 8.0f + std::clamp(scroll / max_scroll, 0.0f, 1.0f) * (track - bar);
    fill(rect(x, top, 4.0f, bar), 2.0f, colors::WHITE, 0.25f);
}

void Painter::draw() {
    rt_->Clear(to_color(colors::BASE, 1.0f));
    draw_wallpaper();
    draw_top_bar();
    transition(Motion::Page, true, PAGE_WAY, &Painter::draw_page);
    transition(Motion::Dropdown, state_.menu != Menu::None, MENU_WAY, &Painter::draw_menu);
    transition(Motion::SignIn, state_.ms_modal_open, {}, &Painter::draw_modal_shade);
    transition(Motion::SignIn, state_.ms_modal_open, MODAL_WAY, &Painter::draw_modal);
    transition(Motion::Notice, state_.toast.has_value(), TOAST_WAY, &Painter::draw_toast);
    if (state_.own_corners) {
        outline(rect(0.0f, 0.0f, at_.w(), at_.h()), WINDOW_RADIUS, colors::WHITE, colors::HOVER_ALPHA);
    }
}

void Painter::draw_page() {
    switch (state_.active_tab) {
    case Tab::Home:
        draw_home();
        break;
    case Tab::Servers:
        draw_servers();
        break;
    case Tab::Settings:
        draw_settings();
        break;
    }
}

void Painter::draw_wallpaper() {
    D2D1_RECT_F window = rect(0.0f, 0.0f, at_.w(), at_.h());
    float blurred = follow(FOLLOW_WALL, state_.active_tab == Tab::Home ? 0.0f : 1.0f);
    if (blurred < 1.0f) {
        draw_sharp_wallpaper(window);
    }
    if (blurred > 0.0f && bitmaps_.wall_blurred) {
        rt_->DrawBitmap(bitmaps_.wall_blurred.Get(), window, blurred, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    }
}

void Painter::draw_sharp_wallpaper(const D2D1_RECT_F& window) {
    if (bitmaps_.wall) {
        D2D1_SIZE_U size = bitmaps_.wall->GetPixelSize();
        Cover cover = cover_fit(static_cast<float>(size.width), static_cast<float>(size.height), at_.w(), at_.h());
        rt_->DrawBitmap(bitmaps_.wall.Get(), snap(rect(cover.x, cover.y, cover.w, cover.h)), 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    }
    const D2D1_GRADIENT_STOP stops[] = {
        {0.0f, to_color(0x0e1218, 0.8f)},
        {0.24f, to_color(0x0f1622, 0.627f)},
        {0.55f, to_color(0x0f1622, 0.549f)},
        {1.0f, to_color(colors::BASE, 0.878f)},
    };
    ComPtr<ID2D1GradientStopCollection> collection;
    ComPtr<ID2D1LinearGradientBrush> shade;
    if (SUCCEEDED(rt_->CreateGradientStopCollection(stops, static_cast<UINT32>(std::size(stops)), D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &collection)) && SUCCEEDED(rt_->CreateLinearGradientBrush(D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES{pt(0.0f, 0.0f), pt(0.0f, at_.h())}, collection.Get(), &shade))) {
        rt_->FillRectangle(window, shade.Get());
    }
}

void Painter::draw_top_bar() {
    constexpr Hit::Kind HITS[] = {Hit::TabHome, Hit::TabServers, Hit::TabSettings};
    for (size_t i = 0; i < std::size(TAB_LABELS); ++i) {
        D2D1_RECT_F r = at_.tab(i);
        bool active = static_cast<size_t>(state_.active_tab) == i;
        text(TAB_LABELS[i], Font::Nav, r, active ? colors::WHITE : hovered(HITS[i]) ? colors::TEXT : colors::SOFT);
    }
    float place = follow(FOLLOW_TAB, static_cast<float>(state_.active_tab));
    size_t before = static_cast<size_t>(place);
    size_t after = std::min(before + 1, std::size(TAB_LABELS) - 1);
    D2D1_RECT_F line = mix(at_.tab(before), at_.tab(after), place - static_cast<float>(before));
    fill({line.left, line.bottom - 4.0f, line.right, line.bottom - 2.0f}, 1.0f, colors::PRIMARY);

    D2D1_RECT_F account = at_.account();
    bool lit = hovered(Hit::Accounts) || state_.menu == Menu::Accounts;
    if (lit) {
        fill(account, BUTTON_RADIUS, colors::WHITE, colors::HOVER_ALPHA);
    }
    uint32_t name_color = lit ? colors::WHITE : colors::TEXT;
    if (const Account* active = state_.accounts.active()) {
        head(active->uuid, account.left + 8.0f, account.top + 7.0f, name_color);
        text(active->username, Font::Text, {account.left + 40.0f, account.top, account.right - 34.0f, account.bottom}, name_color);
        arrow_down(account.right - 18.0f, mid_y(account), 12.0f, name_color);
    } else {
        icon(Icon::User, account.left + 17.0f, mid_y(account), 18.0f, name_color);
        text("Sign in", Font::Text, {account.left + 36.0f, account.top, account.right, account.bottom}, name_color);
    }

    icon_button(Icon::Minimize, at_.minimize(), 17.0f, hovered(Hit::Minimize));
    D2D1_RECT_F close = at_.close();
    if (hovered(Hit::Close)) {
        fill(close, BUTTON_RADIUS, colors::RED);
        icon(Icon::Close, mid_x(close), mid_y(close), 17.0f, colors::WHITE);
    } else {
        icon_button(Icon::Close, close, 17.0f, false);
    }
}