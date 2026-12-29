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
        return server.online ? std::to_string(*server.online) + " online" : "Online";
    case PingState::Offline:
        return "Offline";
    default:
        return "Checking...";
    }
}

std::string without_color_codes(const std::string& name) {
    std::wstring out;
    std::wstring in = wide(name);
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] == L'\u00a7') {
            ++i;
        } else {
            out.push_back(in[i]);
        }
    }
    return narrow(out);
}

}

void Painter::draw_servers() {
    put_text("Servers", fmt_.title, rect(20.0f, 82.0f, 200.0f, 38.0f), colors::TEXT_PRIMARY);
    button(w_ - 158.0f, 86.0f, 96.0f, 34.0f, "Add server", false, hovered(Hit::SrvAdd));
    button(w_ - 54.0f, 86.0f, 34.0f, 34.0f, "", false, hovered(Hit::SrvRefresh));
    icons::draw_refresh(canvas_, brush(colors::TEXT_PRIMARY), w_ - 37.0f, 103.0f, 6.5f);

    if (state_.servers.empty() && !state_.server_editor) {
        put_text("No servers yet", fmt_.body_center, rect(20.0f, 260.0f, w_ - 40.0f, 40.0f), colors::TEXT_MUTED);
        return;
    }
    rt_->PushAxisAlignedClip(rect(0.0f, SERVERS_TOP, w_, std::max(footer_y_ - SERVERS_TOP, 1.0f)), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    if (state_.server_editor) {
        draw_server_editor(*state_.server_editor);
    }
    for (size_t i = 0; i < state_.servers.size(); ++i) {
        if (!state_.server_editor || state_.server_editor->index != i) {
            draw_server_row(i, state_.servers[i]);
        }
    }
    rt_->PopAxisAlignedClip();
    draw_scrollbar(state_.scroll_servers, state_.max_scroll_servers());
}

void Painter::draw_server_row(size_t i, const ServerEntry& srv) {
    D2D1_RECT_F row = server_row_rect(state_.server_row(i), w_, state_.scroll_servers);
    bool hov = hovered({Hit::SrvPlay, i}) || hovered({Hit::SrvEdit, i}) || hovered({Hit::SrvDelete, i});
    fill_rr(rrect(row.left, row.top, row.right - row.left, SERVER_ROW_H, 8.0f), hov ? colors::BG_ELEVATED : colors::BG_SURFACE);

    D2D1_RECT_F icon = rect(row.left + 10.0f, row.top + 10.0f, SERVER_ICON_DIP, SERVER_ICON_DIP);
    auto bitmap = bitmaps_.server_icons.find(srv.icon);
    if (bitmap != bitmaps_.server_icons.end() && bitmap->second) {
        rt_->DrawBitmap(bitmap->second.Get(), icon);
    } else {
        rt_->FillRectangle(icon, brush(colors::BG_HOVER));
        icons::draw_cube(canvas_, brush(colors::TEXT_DIM), icon.left + 22.0f, icon.top + 22.0f, 10.0f);
    }
    if (hovered({Hit::SrvPlay, i})) {
        rt_->FillRectangle(icon, brush(0x000000, 0.55f));
        icons::draw_play(canvas_, brush(colors::TEXT_PRIMARY), icon.left + 22.0f, icon.top + 22.0f, 10.0f);
    }

    float text_x = icon.right + 14.0f;
    float text_w = row.right - 250.0f - text_x;
    rt_->PushAxisAlignedClip(rect(text_x, row.top, text_w, SERVER_ROW_H), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    put_text(without_color_codes(srv.name), fmt_.body_bold, rect(text_x, row.top + 11.0f, text_w, 22.0f), colors::TEXT_PRIMARY);
    put_text(srv.address, fmt_.small_left, rect(text_x, row.top + 32.0f, text_w, 18.0f), colors::TEXT_MUTED);
    rt_->PopAxisAlignedClip();

    float mid = row.top + SERVER_ROW_H * 0.5f;
    put_text(ping_label(srv), fmt_.small_right, rect(row.right - 236.0f, row.top, 120.0f, SERVER_ROW_H), srv.ping == PingState::Offline ? OFFLINE_RED : colors::TEXT_PRIMARY);
    rt_->FillEllipse(D2D1_ELLIPSE{pt(row.right - 102.0f, mid), 4.0f, 4.0f}, brush(ping_color(srv.ping)));
    bool armed = state_.remove_server_confirm && state_.remove_server_confirm->index == i;
    icons::draw_edit(canvas_, brush(hovered({Hit::SrvEdit, i}) ? colors::TEXT_PRIMARY : colors::TEXT_DIM), row.right - 62.0f, mid, 6.0f);
    icons::draw_close(canvas_, brush(armed ? OFFLINE_RED : hovered({Hit::SrvDelete, i}) ? colors::TEXT_PRIMARY : colors::TEXT_DIM), row.right - 26.0f, mid, 5.0f);
}

void Painter::draw_server_editor(const ServerEditor& editor) {
    D2D1_RECT_F row = server_row_rect(editor.index.value_or(0), w_, state_.scroll_servers);
    fill_rr(rrect(row.left, row.top, row.right - row.left, SERVER_ROW_H, 8.0f), colors::BG_ELEVATED);
    ServerEditorLayout at = server_editor_layout(row);
    float field_w = at.name.right - at.name.left;
    input_box(at.name.left, at.name.top, field_w, 34.0f, editor.name, "Name", TextField::ServerName);
    input_box(at.address.left, at.address.top, field_w, 34.0f, editor.address, "Address", TextField::ServerAddr);
    button(at.save.left, at.save.top, 76.0f, 34.0f, "Save", true, hovered(Hit::SrvSave));
    button(at.cancel.left, at.cancel.top, 76.0f, 34.0f, "Cancel", false, hovered(Hit::SrvCancel));
}