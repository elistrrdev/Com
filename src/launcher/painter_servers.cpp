#include "launcher/painter.h"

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

std::string plain_name(const std::string& name) {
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

void Painter::draw_servers() {
    D2D1_RECT_F add = at_.server_add();
    fill(add, BUTTON_RADIUS, hovered(Hit::SrvAdd) ? colors::PRIMARY_HOVER : colors::PRIMARY);
    icon(Icon::Plus, add.left + 23.5f, mid_y(add), 15.0f, colors::INK, 1.0f, ICON_LINE_BOLD);
    text("Add server", Font::Strong, {add.left + 40.0f, add.top, add.right, add.bottom}, colors::INK);

    D2D1_RECT_F refresh = at_.server_refresh();
    glass(refresh, RADIUS, hovered(Hit::SrvRefresh));
    icon(Icon::Refresh, mid_x(refresh), mid_y(refresh), 17.0f, hovered(Hit::SrvRefresh) ? colors::WHITE : colors::SOFT);

    D2D1_RECT_F version = at_.server_version();
    glass(version, BUTTON_RADIUS, hovered(Hit::SrvVersion) || state_.menu == Menu::ServersVersion);
    text("Play with " + state_.settings.selected_version, Font::Text, {version.left + 16.0f, version.top, version.right - 28.0f, version.bottom}, colors::TEXT);
    arrow_down(version.right - 22.0f, mid_y(version), 12.0f, colors::TEXT);

    if (state_.servers.empty() && !state_.server_editor) {
        text("No servers yet", Font::Text, {0.0f, SERVERS_TOP, at_.w(), at_.h() - EDGE}, colors::SOFT, ALIGN_CENTER);
        return;
    }
    clip(at_.server_view());
    if (state_.server_editor) {
        draw_server_editor(*state_.server_editor);
    }
    for (size_t i = 0; i < state_.servers.size(); ++i) {
        if (!state_.server_editor || state_.server_editor->index != i) {
            draw_server_row(i, state_.servers[i]);
        }
    }
    unclip();
    scrollbar(at_.server_view(), at_.w() - 16.0f, state_.scroll_servers, state_.max_scroll_servers());
}

void Painter::draw_server_icon(const std::string& id, const D2D1_RECT_F& r, bool quick) {
    auto found = bitmaps_.server_icons.find(id);
    if (found != bitmaps_.server_icons.end() && found->second.row && found->second.quick) {
        bitmap(quick ? found->second.quick.Get() : found->second.row.Get(), r, BUTTON_RADIUS, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        return;
    }
    fill(r, BUTTON_RADIUS, colors::FIELD);
    icon(Icon::Game, mid_x(r), mid_y(r), 22.0f, colors::SOFT);
}

void Painter::draw_server_row(size_t i, const ServerEntry& server) {
    ServerRowLayout row = at_.server_row(i);
    if (row.box.bottom < SERVERS_TOP || row.box.top > at_.h()) {
        return;
    }
    bool hover = width_of(row.play) > 0.0f;
    glass(row.box, RADIUS, hover);
    draw_server_icon(server.icon, row.icon, false);
    text(plain_name(server.name), Font::Name, {row.text.left, row.box.top + 13.5f, row.text.right, row.box.top + 33.5f}, colors::TEXT);
    text(server.address, Font::Address, {row.text.left, row.box.top + 33.5f, row.text.right, row.box.top + 50.5f}, colors::SOFT);

    D2D1_RECT_F status = row.status;
    if (server.ping == PingState::Online) {
        rt_->FillEllipse({pt(status.right - 4.0f, mid_y(status)), 4.0f, 4.0f}, brush(colors::GREEN));
        status.right -= 17.0f;
        text(ping_label(server), Font::Light, status, colors::TEXT, ALIGN_RIGHT);
    } else {
        text(ping_label(server), Font::Text, status, server.ping == PingState::Offline ? colors::RED_TEXT : colors::DIM, ALIGN_RIGHT);
    }
    if (hover) {
        fill(row.play, BUTTON_RADIUS, hovered({Hit::SrvPlay, i}) ? colors::PRIMARY_HOVER : colors::PRIMARY);
        icon(Icon::Play, row.play.left + 22.0f, mid_y(row.play), 12.0f, colors::INK);
        text("Play", Font::Strong, {row.play.left + 37.0f, row.play.top, row.play.right, row.play.bottom}, colors::INK);
    }
    icon_button(Icon::Edit, row.edit, 17.0f, hovered({Hit::SrvEdit, i}));
    if (state_.removing_server(i)) {
        button(row.remove, "Remove?", BUTTON_RED, hovered({Hit::SrvDelete, i}));
    } else {
        icon_button(Icon::Close, row.remove, 17.0f, hovered({Hit::SrvDelete, i}));
    }
}

void Painter::draw_server_editor(const ServerEditor& editor) {
    ServerEditorLayout at = at_.server_editor();
    glass(at.box);
    draw_server_icon(editor.index && *editor.index < state_.servers.size() ? state_.servers[*editor.index].icon : std::string(), at.icon, false);
    input(at.name, editor.name, "Name", TextField::ServerName);
    input(at.address, editor.address, "Address", TextField::ServerAddr);
    button(at.save, "Save", BUTTON_PRIMARY, hovered(Hit::SrvSave));
    button(at.cancel, "Cancel", BUTTON_NORMAL, hovered(Hit::SrvCancel));
}