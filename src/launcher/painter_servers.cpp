#include "launcher/painter.h"

namespace {

constexpr uint32_t ONLINE_GREEN = 0x3ad17a;
constexpr uint32_t OFFLINE_RED = 0xe06c75;

uint32_t ping_color(PingState state) {
    switch (state) {
    case PingState::Online:
        return ONLINE_GREEN;
    case PingState::Offline:
        return OFFLINE_RED;
    default:
        return colors::TEXT_DIM;
    }
}

std::string ping_label(const ServerEntry& server) {
    switch (server.ping) {
    case PingState::Online:
        return server.online ? std::to_string(*server.online) + " Online" : "Online";
    case PingState::Offline:
        return "Offline";
    default:
        return "Checking...";
    }
}

}

void Painter::draw_servers() {
    put_text("Servers", fmt_.title, rect(20.0f, 82.0f, 200.0f, 38.0f), colors::TEXT_PRIMARY);
    float refresh_x = w_ - 20.0f - 34.0f;
    float add_x = refresh_x - 8.0f - 72.0f;
    float input_w = 210.0f;
    float input_x = add_x - 8.0f - input_w;
    float sync_x = input_x - 8.0f - 146.0f;
    button(sync_x, 86.0f, 146.0f, 34.0f, "Sync with in-game", false, hovered(Hit::SrvSync));
    input_box(input_x, 86.0f, input_w, 34.0f, state_.server_input, "Server address", TextField::ServerAddr);
    button(add_x, 86.0f, 72.0f, 34.0f, "+ Add", false, hovered(Hit::SrvAdd));
    D2D1_ROUNDED_RECT refresh_rr = rrect(refresh_x, 86.0f, 34.0f, 34.0f, 7.0f);
    fill_rr(refresh_rr, hovered(Hit::SrvRefresh) ? colors::BG_HOVER : colors::BG_ELEVATED);
    stroke_rr(refresh_rr, colors::BORDER_STRONG);
    icons::draw_refresh(canvas_, brush(colors::TEXT_PRIMARY), refresh_x + 17.0f, 103.0f, 6.5f);

    if (state_.servers.empty()) {
        D2D1_ROUNDED_RECT empty = rrect(20.0f, 142.0f, w_ - 40.0f, 120.0f, 12.0f);
        fill_rr(empty, colors::BG_SURFACE);
        stroke_rr(empty, colors::BORDER);
        put_text("No servers saved yet.", fmt_.body_bold, rect(42.0f, 168.0f, 300.0f, 26.0f), colors::TEXT_PRIMARY);
        put_text("Type a server address above and click + Add to save it to %APPDATA%\\Com-Client\\config\\servers.json.", fmt_.body, rect(42.0f, 198.0f, w_ - 84.0f, 40.0f), colors::TEXT_MUTED);
        return;
    }
    rt_->PushAxisAlignedClip(rect(0.0f, SERVERS_TOP, w_, std::max(footer_y_ - SERVERS_TOP, 1.0f)), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    for (size_t i = 0; i < state_.servers.size(); ++i) {
        draw_server_card(i, state_.servers[i]);
    }
    rt_->PopAxisAlignedClip();
    draw_scrollbar(state_.scroll_servers, state_.max_scroll_servers());
}

void Painter::draw_server_card(size_t i, const ServerEntry& srv) {
    D2D1_RECT_F area = server_card_rect(i, w_, state_.scroll_servers);
    float card_w = area.right - area.left;
    float x0 = area.left;
    float y0 = area.top;
    bool hov = hovered({Hit::SrvPlay, i}) || hovered({Hit::SrvDelete, i});
    D2D1_ROUNDED_RECT card = rrect(x0, y0, card_w, 110.0f, 10.0f);
    fill_rr(card, hov ? colors::BG_ELEVATED : colors::BG_SURFACE);
    stroke_rr(card, colors::BORDER_STRONG);
    rt_->FillEllipse(D2D1_ELLIPSE{pt(x0 + 20.0f, y0 + 20.0f), 4.5f, 4.5f}, brush(ping_color(srv.ping)));
    std::string online = ping_label(srv);
    put_text(online, fmt_.small_left, rect(x0 + 30.0f, y0 + 10.0f, 120.0f, 20.0f), colors::TEXT_PRIMARY);
    if (hov) {
        bool armed = state_.remove_server_confirm && state_.remove_server_confirm->index == i;
        icons::draw_close(canvas_, brush(armed ? OFFLINE_RED : colors::TEXT_MUTED), x0 + card_w - 19.0f, y0 + 19.0f, 3.8f);
    }
    D2D1_ROUNDED_RECT badge = rrect(x0 + 14.0f, y0 + 58.0f, 34.0f, 34.0f, 7.0f);
    fill_rr(badge, colors::SECONDARY, 0.25f);
    stroke_rr(badge, colors::PRIMARY, 0.6f);
    icons::draw_cube(canvas_, brush(colors::HIGHLIGHT), x0 + 31.0f, y0 + 75.0f, 8.0f);
    put_text(srv.name, fmt_.body_bold, rect(x0 + 56.0f, y0 + 56.0f, card_w - 92.0f, 22.0f), colors::TEXT_PRIMARY);
    put_text(srv.address, fmt_.small_left, rect(x0 + 56.0f, y0 + 76.0f, card_w - 92.0f, 18.0f), colors::TEXT_MUTED);
    icons::draw_play(canvas_, brush(hov ? colors::HIGHLIGHT : colors::TEXT_MUTED), x0 + card_w - 22.0f, y0 + 75.0f, 7.5f);
}