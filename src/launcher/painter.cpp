#include "launcher/painter.h"

#include "shared/version.h"

CodeGroup ms_code_group(IDWriteFactory* dwrite, IDWriteTextFormat* format, float modal_x, const std::string& code) {
    float code_w = static_cast<float>(code.size()) * 13.0f;
    std::wstring wt = wide(code);
    ComPtr<IDWriteTextLayout> layout;
    if (SUCCEEDED(dwrite->CreateTextLayout(wt.c_str(), static_cast<UINT32>(wt.size()), format, 300.0f, 40.0f, &layout))) {
        DWRITE_TEXT_METRICS m{};
        if (SUCCEEDED(layout->GetMetrics(&m))) {
            code_w = m.width;
        }
    }
    float gap = 10.0f;
    float icon_w = 12.0f;
    float start_x = modal_x + (360.0f - (code_w + gap + icon_w)) * 0.5f;
    return {start_x, code_w, start_x + code_w + gap};
}

ID2D1SolidColorBrush* Painter::brush(uint32_t hex, float a) {
    brush_->SetColor(to_color(hex, a));
    return brush_;
}

void Painter::put_text(std::string_view s, const ComPtr<IDWriteTextFormat>& format, const D2D1_RECT_F& r, uint32_t hex, float a) {
    std::wstring wt = wide(s);
    rt_->DrawText(wt.c_str(), static_cast<UINT32>(wt.size()), format.Get(), r, brush(hex, a), D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

void Painter::fill_rr(const D2D1_ROUNDED_RECT& r, uint32_t hex, float a) {
    rt_->FillRoundedRectangle(r, brush(hex, a));
}

void Painter::stroke_rr(const D2D1_ROUNDED_RECT& r, uint32_t hex, float a, float line) {
    rt_->DrawRoundedRectangle(r, brush(hex, a), line);
}

ComPtr<ID2D1LinearGradientBrush> Painter::gradient(std::span<const D2D1_GRADIENT_STOP> stops, D2D1_POINT_2F from, D2D1_POINT_2F to) {
    ComPtr<ID2D1GradientStopCollection> collection;
    ComPtr<ID2D1LinearGradientBrush> out;
    if (SUCCEEDED(rt_->CreateGradientStopCollection(stops.data(), static_cast<UINT32>(stops.size()), D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &collection))) {
        rt_->CreateLinearGradientBrush(D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES{from, to}, collection.Get(), &out);
    }
    return out;
}

bool Painter::draw_avatar(const std::string& uuid, float x, float y) {
    auto it = bitmaps_.avatars.find(uuid);
    if (it == bitmaps_.avatars.end()) {
        return false;
    }
    D2D1_BITMAP_BRUSH_PROPERTIES tile{D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR};
    D2D1_BRUSH_PROPERTIES place{1.0f, D2D1::Matrix3x2F(18.0f / 8.0f, 0.0f, 0.0f, 18.0f / 8.0f, x, y)};
    ComPtr<ID2D1BitmapBrush> head;
    if (FAILED(rt_->CreateBitmapBrush(it->second.Get(), tile, place, &head))) {
        return false;
    }
    rt_->FillRoundedRectangle(rrect(x, y, 18.0f, 18.0f, 3.0f), head.Get());
    return true;
}

void Painter::button(float x, float y, float bw, float bh, std::string_view label, bool active, bool hover, bool danger) {
    uint32_t bg = hover ? colors::BG_HOVER : colors::BG_ELEVATED;
    uint32_t border = colors::BORDER_STRONG;
    if (danger) {
        bg = hover ? 0x4b1e24 : 0x35181c;
        border = 0x7a343d;
    } else if (active) {
        bg = colors::SECONDARY;
        border = colors::HIGHLIGHT;
    }
    D2D1_ROUNDED_RECT rr = rrect(x, y, bw, bh, 7.0f);
    fill_rr(rr, bg);
    stroke_rr(rr, border);
    put_text(label, fmt_.btn, rect(x + 4.0f, y, bw - 8.0f, bh), colors::TEXT_PRIMARY);
}

void Painter::checkbox(float x, float y, std::string_view label, bool checked, bool hover) {
    D2D1_ROUNDED_RECT bx = rrect(x, y + 3.0f, 16.0f, 16.0f, 4.0f);
    fill_rr(bx, checked ? colors::PRIMARY : hover ? colors::BG_HOVER : colors::BG_ELEVATED);
    stroke_rr(bx, checked ? colors::HIGHLIGHT : colors::BORDER_STRONG);
    if (checked) {
        icons::draw_check(canvas_, brush(0xffffff), x + 8.0f, y + 11.0f, 5.0f);
    }
    put_text(label, fmt_.small_left, rect(x + 24.0f, y, 220.0f, 22.0f), hover ? colors::TEXT_PRIMARY : 0xd2d7e2);
}

void Painter::input_box(float x, float y, float bw, float bh, const std::string& value, std::string_view placeholder, TextField field) {
    bool focused = state_.focused_field == field;
    D2D1_ROUNDED_RECT rr = rrect(x, y, bw, bh, 7.0f);
    fill_rr(rr, colors::BG_SURFACE);
    stroke_rr(rr, focused ? colors::PRIMARY : colors::BORDER_STRONG);
    D2D1_RECT_F inner = rect(x + 10.0f, y, bw - 20.0f, bh);
    if (value.empty() && !focused) {
        put_text(placeholder, fmt_.small_left, inner, colors::TEXT_DIM);
    } else {
        put_text(focused ? value + "|" : value, fmt_.small_left, inner, colors::TEXT_PRIMARY);
    }
}

void Painter::section(std::string_view title, std::string_view desc, float y, float title_w, float desc_w) {
    put_text(title, fmt_.section, rect(20.0f, y, title_w, 22.0f), colors::TEXT_PRIMARY);
    put_text(desc, fmt_.small_left, rect(20.0f, y + 22.0f, desc_w, 20.0f), colors::TEXT_MUTED);
}

void Painter::draw() {
    rt_->Clear(to_color(colors::BG_BASE, 1.0f));
    draw_wallpaper();
    draw_top_bar();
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
    case Tab::About:
        draw_about();
        break;
    }
    draw_footer();
    if (state_.accounts_open) {
        draw_accounts_menu();
    }
    if (state_.ms_modal_open) {
        draw_ms_modal();
    }
    if (state_.toast) {
        draw_toast(*state_.toast);
    }
    draw_window_tooltip();
}

void Painter::draw_wallpaper() {
    if (!bitmaps_.wall) {
        return;
    }
    float wall_h = state_.active_tab == Tab::Home ? 260.0f : 150.0f;
    rt_->PushAxisAlignedClip(rect(0.0f, 0.0f, w_, wall_h), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    rt_->DrawBitmap(bitmaps_.wall.Get(), rect(0.0f, -90.0f, w_, w_ * (941.0f / 1672.0f)), 0.34f, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
    rt_->PopAxisAlignedClip();
    const D2D1_GRADIENT_STOP stops[] = {
        {0.0f, to_color(colors::BG_BASE, 0.25f)},
        {0.55f, to_color(colors::BG_BASE, 0.72f)},
        {1.0f, to_color(colors::BG_BASE, 1.0f)},
    };
    if (auto fade = gradient(stops, pt(0.0f, 0.0f), pt(0.0f, wall_h))) {
        rt_->FillRectangle(rect(0.0f, 0.0f, w_, wall_h + 1.0f), fade.Get());
    }
}

void Painter::draw_top_bar() {
    const Account* active = state_.accounts.active();
    float acc_w = active ? 150.0f : 98.0f;
    D2D1_ROUNDED_RECT acc_rr = rrect(20.0f, 18.0f, acc_w, 36.0f, 8.0f);
    fill_rr(acc_rr, hovered(Hit::Accounts) || state_.accounts_open ? colors::BG_HOVER : colors::BG_ELEVATED);
    stroke_rr(acc_rr, colors::BORDER_STRONG);
    if (!active || !draw_avatar(active->uuid, 29.0f, 27.0f)) {
        icons::draw_user(canvas_, brush(colors::TEXT_PRIMARY), 38.0f, 36.0f);
    }
    put_text(active ? active->username : "Sign In", fmt_.btn, rect(48.0f, 18.0f, acc_w - 36.0f, 36.0f), colors::TEXT_PRIMARY);

    float cx = w_ * 0.5f;
    auto nav_tab = [&](const char* label, float x, float tw, Tab tab, Hit hit) {
        uint32_t col = state_.active_tab == tab ? colors::TEXT_PRIMARY : hovered(hit) ? 0xd4dae6 : colors::TEXT_MUTED;
        put_text(label, fmt_.nav, rect(x, 20.0f, tw, 32.0f), col);
    };
    nav_tab("HOME", cx - 196.0f, 74.0f, Tab::Home, Hit::TabHome);
    nav_tab("SERVERS", cx - 118.0f, 82.0f, Tab::Servers, Hit::TabServers);
    if (bitmaps_.logo) {
        D2D1_RECT_F dest = rect(std::round(cx - NAV_LOGO_DIP * 0.5f), 16.0f, NAV_LOGO_DIP, NAV_LOGO_DIP);
        rt_->DrawBitmap(bitmaps_.logo.Get(), dest, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
    }
    nav_tab("SETTINGS", cx + 36.0f, 84.0f, Tab::Settings, Hit::TabSettings);
    nav_tab("ABOUT", cx + 124.0f, 74.0f, Tab::About, Hit::TabAbout);

    float close_x = w_ - 56.0f;
    float min_x = close_x - 44.0f;
    D2D1_ROUNDED_RECT min_rr = rrect(min_x, 18.0f, 36.0f, 36.0f, 8.0f);
    fill_rr(min_rr, hovered(Hit::Minimize) ? colors::BG_HOVER : colors::BG_ELEVATED);
    stroke_rr(min_rr, colors::BORDER_STRONG);
    icons::draw_minus(canvas_, brush(colors::TEXT_PRIMARY), min_x + 18.0f, 36.0f);

    D2D1_ROUNDED_RECT close_rr = rrect(close_x, 18.0f, 36.0f, 36.0f, 8.0f);
    fill_rr(close_rr, hovered(Hit::Close) ? colors::CLOSE_HOVER_BG : colors::BG_ELEVATED);
    stroke_rr(close_rr, hovered(Hit::Close) ? colors::CLOSE_HOVER_BORDER : colors::BORDER_STRONG);
    icons::draw_close(canvas_, brush(colors::TEXT_PRIMARY), close_x + 18.0f, 36.0f, 4.8f);
}

void Painter::draw_footer() {
    float ly = std::floor(footer_y_) + 0.5f;
    rt_->DrawLine(pt(0.0f, ly), pt(w_, ly), brush(colors::BORDER), 1.0f);
    if (bitmaps_.logo_grey) {
        D2D1_RECT_F dest = rect(18.0f, footer_y_ + 10.0f, FOOTER_LOGO_DIP, FOOTER_LOGO_DIP);
        rt_->DrawBitmap(bitmaps_.logo_grey.Get(), dest, 0.85f, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
    }
    put_text(version::APP_VERSION, fmt_.small_left, rect(42.0f, footer_y_, 200.0f, 38.0f), colors::TEXT_DIM);
    put_text(version::FOOTER_DISCLAIMER, fmt_.small_right, rect(w_ - 380.0f, footer_y_, 360.0f, 38.0f), colors::TEXT_DIM);
}

void Painter::draw_window_tooltip() {
    bool minimize = hovered(Hit::Minimize);
    if (state_.ms_modal_open || (!minimize && !hovered(Hit::Close))) {
        return;
    }
    float close_x = w_ - 56.0f;
    float min_x = close_x - 44.0f;
    float tx = minimize ? min_x - 18.0f : close_x - 10.0f;
    float tw = minimize ? 72.0f : 56.0f;
    float ty = 62.0f;
    fill_rr(rrect(tx, ty, tw, 28.0f, 7.0f), colors::BG_ELEVATED);
    stroke_rr(rrect(tx, ty, tw, 28.0f, 7.0f), colors::BORDER_STRONG);
    put_text(minimize ? "Minimize" : "Close", fmt_.tooltip, rect(tx, ty, tw, 28.0f), colors::TEXT_PRIMARY);
}