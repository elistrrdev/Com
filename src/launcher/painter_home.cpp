#include "launcher/painter.h"

namespace {

struct LaunchColors {
    uint32_t body;
    uint32_t top;
    uint32_t bottom;
    uint32_t ink;
};

LaunchColors launch_colors(HeroState state) {
    switch (state) {
    case HeroState::Launching:
        return {0x263044, 0x263044, 0x5b82c8, colors::WHITE};
    case HeroState::Running:
        return {0x3fae6d, 0x7fd6a2, 0x2f8a54, 0x06180d};
    case HeroState::Error:
    case HeroState::Crashed:
        return {colors::RED, 0xee959c, 0xa63d46, colors::WHITE};
    default:
        return {colors::PRIMARY, 0xa9c3f3, 0x5b82c8, colors::INK};
    }
}

}

void Painter::draw_home() {
    logo(bitmaps_.logo_home.Get(), (at_.w() - LOGO_HOME_W) * 0.5f, 148.0f, LOGO_HOME_W);
    draw_launch_button();
    if (at_.quick_visible()) {
        draw_quick_servers();
    } else {
        draw_status_line();
    }
}

void Painter::draw_launch_button() {
    D2D1_RECT_F box = snap(at_.launch());
    LaunchColors look = launch_colors(state_.hero_state);
    bool launching = state_.hero_state == HeroState::Launching;
    bool busy = state_.hero_busy();
    if (launching) {
        fill(box, RADIUS, look.body);
        clip({box.left, box.top, box.left + width_of(box) * std::clamp(state_.progress, 0.0f, 1.0f), box.bottom});
        fill(box, RADIUS, colors::SECONDARY);
        unclip();
    } else {
        fill(box, RADIUS, look.bottom);
        fill({box.left, box.top, box.right, box.bottom - 3.0f}, RADIUS, look.top);
        fill({box.left, box.top + line_, box.right, box.bottom - 3.0f}, RADIUS, look.body);
    }

    D2D1_RECT_F arrow = at_.launch_arrow();
    bool main_hover = hovered(Hit::LaunchMain);
    bool arrow_hover = hovered(Hit::LaunchArrow) || state_.menu == Menu::LaunchVersion;
    if (!busy && (main_hover || arrow_hover)) {
        bool pressed = main_hover && state_.hero_pressed;
        clip(main_hover ? at_.launch_main() : arrow);
        fill(box, RADIUS, pressed ? colors::BLACK : colors::WHITE, 0.12f);
        unclip();
    }
    float faded = busy ? 0.35f : 1.0f;
    float split = snap(arrow.left);
    rt_->FillRectangle({split, box.top, split + line_, box.bottom}, brush(look.bottom, faded));
    arrow_down(mid_x(arrow), mid_y(arrow), 18.0f, look.ink, faded, ICON_LINE_BOLD);

    const std::string& version = state_.settings.selected_version;
    switch (state_.hero_state) {
    case HeroState::Launching:
        draw_launch_label("Launching " + version, std::nullopt, 0.0f, look.ink);
        break;
    case HeroState::Running:
        draw_launch_label("Running " + version, std::nullopt, 0.0f, look.ink);
        break;
    case HeroState::Error:
    case HeroState::Crashed:
        draw_launch_label("Launch again", Icon::Refresh, 20.0f, look.ink);
        break;
    default:
        if (state_.accounts.active()) {
            draw_launch_label("Launch " + version, Icon::Play, 18.0f, look.ink);
        } else {
            draw_launch_label("Sign in", std::nullopt, 0.0f, look.ink);
        }
        break;
    }
}

void Painter::draw_launch_label(const std::string& label, std::optional<Icon> id, float icon_size, uint32_t ink) {
    D2D1_RECT_F box = at_.launch_main();
    float text_w = fonts_.width(Font::Title, label);
    float gap = id ? 12.0f : 0.0f;
    float x = mid_x(box) - (icon_size + gap + text_w) * 0.5f;
    if (id) {
        icon(*id, x + icon_size * 0.5f, mid_y(box), icon_size, ink, 1.0f, ICON_LINE_BOLD);
    }
    text(label, Font::Title, {x + icon_size + gap, box.top, box.right, box.bottom}, ink);
}

void Painter::draw_quick_servers() {
    std::optional<size_t> lit;
    for (size_t i = 0; i < state_.quick_count(); ++i) {
        D2D1_RECT_F box = at_.quick(i);
        if (hovered({Hit::QuickServer, i})) {
            lit = i;
            fill(box, 9.0f, colors::PRIMARY);
        } else {
            glass(box, 9.0f);
        }
        draw_server_icon(state_.servers[i].icon, rect(box.left + 5.0f, box.top + 5.0f, QUICK_ICON, QUICK_ICON), true);
    }
    if (lit) {
        draw_quick_tip(*lit);
    }
}

void Painter::draw_quick_tip(size_t index) {
    const ServerEntry& server = state_.servers[index];
    std::string name = plain_name(server.name);
    std::string players = ping_label(server);
    float name_w = std::min(fonts_.width(Font::Text, name), 300.0f);
    float players_w = fonts_.width(Font::Light, players);
    float width = 13.0f + name_w + 9.0f + players_w + 13.0f;
    D2D1_RECT_F box = at_.quick(index);
    D2D1_RECT_F tip = rect(mid_x(box) - width * 0.5f, box.top + 60.0f, width, 34.0f);
    popup(tip);
    text(name, Font::Text, {tip.left + 13.0f, tip.top, tip.left + 13.0f + name_w, tip.bottom}, colors::TEXT);
    text(players, Font::Light, {tip.right - 13.0f - players_w, tip.top, tip.right - 13.0f, tip.bottom}, server.ping == PingState::Offline ? colors::RED_TEXT : colors::SOFT);
}

void Painter::draw_status_line() {
    if (state_.status_text.empty()) {
        return;
    }
    StatusLineLayout line = at_.status_line();
    fill(line.box, RADIUS, colors::GLASS, 0.88f);
    text(state_.status_text, Font::Text, line.text, colors::TEXT, ALIGN_LEFT, true);
    if (width_of(line.button) > 0.0f) {
        button(line.button, at_.report_label(), BUTTON_NORMAL, hovered(Hit::OpenReport));
    }
}