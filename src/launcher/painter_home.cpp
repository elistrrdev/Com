#include "launcher/painter.h"
#include "shared/version.h"

namespace {

constexpr float HERO_W = 340.0f;
constexpr float HERO_H = 72.0f;
constexpr float HERO_Y = 98.0f;
constexpr float CARD_Y = 272.0f;

struct HeroPalette {
    uint32_t glow;
    uint32_t top;
    uint32_t mid;
    uint32_t bottom;
    uint32_t rim;
    uint32_t shadow;
    float glow_alpha;
};

HeroPalette hero_palette(HeroState state, bool pressed, bool hover) {
    switch (state) {
    case HeroState::Launching:
        return {colors::SECONDARY, 0x6f93d4, 0x4f72b0, 0x3e5c91, 0x9bb4e8, 0x0f1d36, 0.038f};
    case HeroState::Running:
        return {0x2f9e5b, 0x5fd38d, 0x2f9e5b, 0x227443, 0x8ae0ac, 0x0f3b21, 0.045f};
    case HeroState::Error:
    case HeroState::Crashed:
        if (pressed) {
            return {0xc94954, 0xc94954, 0xa6323c, 0x7a222a, 0xd47d84, 0x360d11, 0.03f};
        }
        if (hover) {
            return {0xc94954, 0xf29098, 0xd85762, 0xa8343e, 0xf7b9be, 0x451217, 0.058f};
        }
        return {0xc94954, 0xeb7c85, 0xc94954, 0x912b35, 0xf2a5ab, 0x451217, 0.045f};
    default:
        if (pressed) {
            return {colors::PRIMARY, 0x6f93d4, 0x577ab8, 0x47679e, 0x8eaee6, 0x0f1d36, 0.03f};
        }
        if (hover) {
            return {colors::PRIMARY, 0xaec3ee, 0x86abea, colors::PRIMARY, 0xd0e0fb, 0x16294a, 0.055f};
        }
        return {colors::PRIMARY, colors::HIGHLIGHT, colors::PRIMARY, 0x5d82c6, 0xbcd0f4, 0x16294a, 0.04f};
    }
}

std::string hero_label(const UiState& state) {
    const std::string& version = state.settings.selected_version;
    switch (state.hero_state) {
    case HeroState::Launching:
        return "LAUNCHING " + version + "...";
    case HeroState::Running:
        return "RUNNING " + version;
    case HeroState::Error:
        return "LAUNCH FAILED";
    case HeroState::Crashed:
        return "CRASHED " + version;
    default:
        return state.accounts.active() ? "LAUNCH " + version : "! SIGN IN";
    }
}

}

void Painter::draw_home() {
    draw_hero();
    draw_status_bar();
    draw_release_card();
}

void Painter::draw_hero() {
    float hw = HERO_W;
    float hh = HERO_H;
    float hx = std::round((w_ - hw) * 0.5f);
    float hy = HERO_Y;
    bool busy = state_.hero_busy();
    bool hover_main = hovered(Hit::HeroMain);
    bool pressed = state_.hero_pressed && hover_main && !busy;
    HeroPalette pal = hero_palette(state_.hero_state, pressed, hover_main);

    for (int step = 10; step >= 1; --step) {
        float f = static_cast<float>(step) / 10.0f;
        float pad = f * 24.0f;
        float rad = 10.0f + pad * 0.7f;
        float alpha = pal.glow_alpha * (1.0f - f * 0.85f);
        fill_rr(rrect(hx - pad, hy - pad * 0.68f, hw + pad * 2.0f, hh + pad * 1.48f, rad), pal.glow, alpha);
    }

    D2D1_ROUNDED_RECT hero_rr = rrect(hx, hy, hw, hh, 10.0f);
    const D2D1_GRADIENT_STOP stops[] = {
        {0.0f, to_color(pal.top, 1.0f)},
        {0.52f, to_color(pal.mid, 1.0f)},
        {1.0f, to_color(pal.bottom, 1.0f)},
    };
    if (auto body = gradient(stops, pt(hx, hy), pt(hx, hy + hh))) {
        rt_->FillRoundedRectangle(hero_rr, body.Get());
    } else {
        fill_rr(hero_rr, pal.mid);
    }

    rt_->PushAxisAlignedClip(rect(hx + 1.0f, hy + 1.0f, hw - 2.0f, hh - 2.0f), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    ComPtr<ID2D1PathGeometry> geo;
    ComPtr<ID2D1GeometrySink> sink;
    if (SUCCEEDED(canvas_.d2d->CreatePathGeometry(&geo)) && SUCCEEDED(geo->Open(&sink))) {
        sink->BeginFigure(pt(hx - 10.0f, hy), D2D1_FIGURE_BEGIN_FILLED);
        sink->AddLine(pt(hx + hw * 0.58f, hy));
        sink->AddLine(pt(hx + hw * 0.24f, hy + hh));
        sink->AddLine(pt(hx - 10.0f, hy + hh));
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        sink->Close();
        rt_->FillGeometry(geo.Get(), brush(0xffffff, pressed ? 0.04f : 0.07f));
    }
    if (bitmaps_.logo) {
        float sz = 58.0f;
        D2D1_RECT_F dest = rect(hx + (hw - 56.0f - sz) * 0.5f + 14.0f, hy + (hh - sz) * 0.5f + 1.0f, sz, sz);
        rt_->DrawBitmap(bitmaps_.logo.Get(), dest, 0.14f, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
    }
    if (hovered(Hit::HeroChevron) && !busy) {
        fill_rr(rrect(hx + hw - 56.0f, hy, 56.0f, hh, 8.0f), 0xffffff, 0.16f);
    }
    float ty = hy + 1.5f;
    rt_->DrawLine(pt(hx + 10.0f, ty), pt(hx + hw - 10.0f, ty), brush(0xffffff, pressed ? 0.18f : 0.42f), 1.2f);
    float by = hy + hh - 1.5f;
    rt_->DrawLine(pt(hx + 10.0f, by), pt(hx + hw - 10.0f, by), brush(0x0b1629, pressed ? 0.35f : 0.25f), 1.5f);
    rt_->PopAxisAlignedClip();

    stroke_rr(hero_rr, pal.rim, 0.85f, 1.2f);
    float dx = std::floor(hx + hw - 56.0f) + 0.5f;
    rt_->DrawLine(pt(dx, hy + 16.0f), pt(dx, hy + hh - 16.0f), brush(0xffffff, 0.24f), 1.0f);

    std::string label = hero_label(state_);
    float text_dy = pressed ? 1.5f : 0.0f;
    put_text(label, fmt_.hero, rect(hx + 12.0f, hy + 1.5f + text_dy, hw - 68.0f, hh), pal.shadow, 0.55f);
    put_text(label, fmt_.hero, rect(hx + 12.0f, hy + text_dy, hw - 68.0f, hh), 0xffffff);
    icons::draw_chevron_down(canvas_, brush(0xffffff, busy ? 0.45f : 1.0f), hx + hw - 28.0f, hy + hh * 0.5f, 6.0f);
}

void Painter::draw_status_bar() {
    uint32_t border = colors::BORDER;
    uint32_t cube = colors::TEXT_MUTED;
    switch (state_.hero_state) {
    case HeroState::Error:
    case HeroState::Crashed:
        border = 0x8f3840;
        cube = 0xe06c75;
        break;
    case HeroState::Running:
        border = 0x2f8a54;
        cube = 0x49c97b;
        break;
    case HeroState::Launching:
        border = 0x4e6c9e;
        cube = colors::HIGHLIGHT;
        break;
    default:
        break;
    }
    D2D1_ROUNDED_RECT rr = rrect(20.0f, 212.0f, w_ - 40.0f, 44.0f, 10.0f);
    fill_rr(rr, colors::BG_SURFACE);
    stroke_rr(rr, border);
    icons::draw_cube(canvas_, brush(cube), 42.0f, 234.0f, 7.5f);
    put_text(state_.status_text, fmt_.body_bold, rect(62.0f, 212.0f, w_ - 130.0f, 44.0f), colors::TEXT_PRIMARY);
    icons::draw_gear(canvas_, brush(hovered(Hit::GearShortcut) ? colors::TEXT_PRIMARY : colors::TEXT_MUTED), w_ - 42.0f, 234.0f, 7.5f);
}

void Painter::draw_release_card() {
    float card_h = footer_y_ - 16.0f - CARD_Y;
    D2D1_ROUNDED_RECT card_rr = rrect(20.0f, CARD_Y, w_ - 40.0f, card_h, 12.0f);
    fill_rr(card_rr, colors::BG_SURFACE);
    if (bitmaps_.banner) {
        float b_w = w_ - 40.0f;
        float b_h = b_w * (1080.0f / 1920.0f);
        float oy = CARD_Y - std::max((b_h - card_h) * 0.5f, 0.0f);
        D2D1_BITMAP_BRUSH_PROPERTIES tile{D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR};
        D2D1_BRUSH_PROPERTIES place{0.28f, D2D1::Matrix3x2F::Translation(20.0f, oy)};
        ComPtr<ID2D1BitmapBrush> banner;
        if (SUCCEEDED(rt_->CreateBitmapBrush(bitmaps_.banner.Get(), tile, place, &banner))) {
            rt_->FillRoundedRectangle(card_rr, banner.Get());
        }
    }
    fill_rr(card_rr, colors::SECONDARY, 0.08f);
    stroke_rr(card_rr, colors::BORDER);
    put_text(std::string("Launcher v") + version::APP_VERSION, fmt_.title, rect(42.0f, 294.0f, w_ - 220.0f, 34.0f), colors::TEXT_PRIMARY);
    put_text("25 DEC 2026", fmt_.small_right, rect(w_ - 190.0f, 294.0f, 148.0f, 28.0f), colors::TEXT_MUTED);
    put_text(
        "Welcome to Com!\n\nThis build includes the full Com Client launcher: Microsoft OAuth2 device code login with DPAPI storage, live server ping and servers.dat sync, managed Java 8, Mojang 1.7.10/1.8.9 downloads, Discord Rich Presence, and silent GitHub tag auto-updates.\n\nClick the arrow on the launch button to switch between 1.8.9 and 1.7.10.",
        fmt_.body,
        rect(42.0f, 342.0f, w_ - 84.0f, 130.0f),
        0xd7dce6);
    fill_rr(rrect(42.0f, footer_y_ - 46.0f, 18.0f, 18.0f, 4.0f), colors::PRIMARY);
    put_text(std::string("Posted by ") + version::PUBLISHER, fmt_.small_left, rect(68.0f, footer_y_ - 48.0f, 220.0f, 22.0f), colors::TEXT_MUTED);
}