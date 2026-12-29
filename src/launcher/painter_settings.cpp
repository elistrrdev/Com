#include "launcher/painter.h"

#include "shared/version.h"

namespace {

constexpr D2D1_POINT_2F PANEL_WAY = {0.0f, 24.0f};

std::string short_path(const std::string& path) {
    size_t last = path.find_last_of('\\');
    size_t before = last == std::string::npos || last == 0 ? std::string::npos : path.find_last_of('\\', last - 1);
    return before == std::string::npos ? path : "..." + path.substr(before);
}

}

void Painter::draw_settings() {
    draw_side();
    glass(at_.panel());
    clip(at_.panel());
    transition(Motion::Panel, true, PANEL_WAY, &Painter::draw_panel);
    unclip();
}

void Painter::draw_side() {
    constexpr Icon ICONS[] = {Icon::Game, Icon::Window, Icon::Refresh, Icon::Info};
    glass(at_.side());
    D2D1_RECT_F mark = at_.side_item(0);
    float down = follow(FOLLOW_SIDE, static_cast<float>(state_.settings_sub)) * height_of(mark);
    fill({mark.left, mark.top + down, mark.right, mark.bottom + down}, ITEM_RADIUS, colors::PRIMARY, 0.18f);
    for (size_t i = 0; i < std::size(SETTINGS_LABELS); ++i) {
        D2D1_RECT_F item = at_.side_item(i);
        bool active = static_cast<size_t>(state_.settings_sub) == i;
        uint32_t color = active ? colors::WHITE : hovered({Hit::SetSub, i}) ? colors::TEXT : colors::SOFT;
        icon(ICONS[i], item.left + 21.0f, mid_y(item), 18.0f, color);
        text(SETTINGS_LABELS[i], Font::Text, {item.left + 42.0f, item.top, item.right, item.bottom}, color);
    }
    float shown = follow(FOLLOW_ADVANCED, state_.settings_sub == SettingsSub::About ? 0.0f : 1.0f);
    if (shown > 0.0f) {
        moved({}, shown, &Painter::draw_advanced);
    }
}

void Painter::draw_advanced() {
    D2D1_RECT_F advanced = at_.advanced();
    text("Advanced", Font::Text, {at_.side().left + 20.0f, advanced.top, advanced.left, advanced.bottom}, colors::SOFT);
    toggle(advanced, state_.settings.show_advanced, hovered(Hit::SetAdvanced), Hit::SetAdvanced);
}

void Painter::draw_panel() {
    if (state_.settings_sub == SettingsSub::About) {
        draw_about();
        return;
    }
    D2D1_RECT_F panel = at_.panel();
    std::vector<SettingRow> rows = setting_rows(state_);
    for (size_t i = 0; i < rows.size(); ++i) {
        D2D1_RECT_F row = at_.setting_row(i);
        if (row.bottom > panel.top && row.top < panel.bottom) {
            draw_setting(i, rows[i]);
        }
    }
    scrollbar(panel, panel.right - 9.0f, state_.scroll_settings, state_.max_scroll_settings());
}

void Painter::draw_setting(size_t index, const SettingRow& row) {
    using Control = SettingRow::Control;
    D2D1_RECT_F r = at_.setting_row(index);
    if (index > 0) {
        split_line(r.left, r.top, width_of(r));
    }
    float mid = mid_y(r);
    float left = r.left + 20.0f;
    float right = r.right - 20.0f;
    if (*row.note) {
        text(row.title, Font::Text, {left, mid - 17.5f, right, mid + 0.5f}, colors::TEXT);
        text(row.note, Font::Small, {left, mid + 1.5f, right, mid + 17.5f}, colors::NOTE);
    } else {
        text(row.title, Font::Text, {left, r.top, right, r.bottom}, colors::TEXT);
    }
    switch (row.control) {
    case Control::Memory:
        draw_memory(index);
        break;
    case Control::Switch:
        toggle(at_.setting_switch(index), row.on, hovered(row.hit), row.hit);
        break;
    case Control::WindowSize:
        draw_window_size(index);
        break;
    case Control::Input:
        input(at_.setting_input(index), row.value, row.placeholder, row.field);
        break;
    case Control::Choice:
        draw_choices(index, row);
        break;
    case Control::Folder:
        draw_folder(index, row);
        break;
    case Control::Button: {
        const char* label = reset_label(state_, row);
        const ButtonStyle& style = state_.reset_armed(row.hit) ? BUTTON_RED : row.danger ? BUTTON_RED_DARK : BUTTON_NORMAL;
        button(at_.setting_button(index, label), label, style, hovered(row.hit));
        break;
    }
    }
}

void Painter::draw_memory(size_t index) {
    MemoryLayout at = at_.memory(index);
    D2D1_RECT_F track = snap(at.track);
    float max_ram = static_cast<float>(state_.max_ram_mb());
    float part = std::clamp((static_cast<float>(state_.settings.ram_mb) - 512.0f) / (max_ram - 512.0f), 0.0f, 1.0f);
    float x = track.left + 9.0f + part * (width_of(track) - 18.0f);
    fill(track, 3.0f, colors::LINE);
    fill({track.left, track.top, x, track.bottom}, 3.0f, colors::PRIMARY);
    rt_->FillEllipse({pt(x, mid_y(track)), 9.0f, 9.0f}, brush(colors::WHITE));
    input(at.field, std::to_string(state_.settings.ram_mb), "", TextField::RamMb, " MB");
}

void Painter::draw_window_size(size_t index) {
    WindowSizeLayout at = at_.window_size(index);
    input(at.width, std::to_string(state_.settings.res_width), "", TextField::ResW);
    text("x", Font::Text, {at.width.right, at.width.top, at.height.left, at.width.bottom}, colors::SOFT, ALIGN_CENTER);
    input(at.height, std::to_string(state_.settings.res_height), "", TextField::ResH);
    fill(at.presets, BUTTON_RADIUS, hovered(Hit::SetPresetsBtn) || state_.menu == Menu::Presets ? colors::BUTTON_HOVER : colors::BUTTON);
    text("Presets", Font::Text, {at.presets.left + 16.0f, at.presets.top, at.presets.right - 28.0f, at.presets.bottom}, colors::TEXT);
    arrow_down(at.presets.right - 22.0f, mid_y(at.presets), 12.0f, colors::TEXT);
}

void Painter::draw_choices(size_t index, const SettingRow& row) {
    fill(at_.choice_box(index, row), BUTTON_RADIUS, colors::FIELD);
    std::vector<D2D1_RECT_F> boxes = at_.choices(index, row);
    float place = follow(row.hit, static_cast<float>(std::min(row.active, boxes.size() - 1)));
    size_t before = static_cast<size_t>(place);
    size_t after = std::min(before + 1, boxes.size() - 1);
    fill(mix(boxes[before], boxes[after], place - static_cast<float>(before)), 4.0f, colors::PRIMARY);
    for (size_t i = 0; i < boxes.size(); ++i) {
        float covered = 1.0f - std::min(std::abs(place - static_cast<float>(i)), 1.0f);
        uint32_t color = mix_color(hovered({row.hit, i}) ? colors::WHITE : colors::SOFT, colors::INK, covered);
        text(row.choices[i], i == row.active ? Font::Strong : Font::Text, boxes[i], color, ALIGN_CENTER);
    }
}

void Painter::draw_folder(size_t index, const SettingRow& row) {
    FolderLayout at = at_.folder(index);
    bool open_hover = hovered({row.hit, FOLDER_OPEN});
    fill(at.path, BUTTON_RADIUS, colors::FIELD);
    outline(at.path, BUTTON_RADIUS, open_hover ? 0x4d576d : colors::LINE);
    icon(Icon::Folder, at.path.left + 21.0f, mid_y(at.path), 16.0f, open_hover ? colors::WHITE : colors::TEXT);
    D2D1_RECT_F inner = {at.path.left + 39.0f, at.path.top, at.path.right - 13.0f, at.path.bottom};
    bool fits = fonts_.width(Font::Light, row.value) <= width_of(inner);
    text(fits ? row.value : short_path(row.value), Font::Light, inner, open_hover ? colors::WHITE : colors::TEXT);
    icon_button(Icon::Refresh, at.reset, 16.0f, hovered({row.hit, FOLDER_RESET}));
    button(at.change, "Change", BUTTON_NORMAL, hovered({row.hit, FOLDER_CHANGE}));
}

void Painter::draw_about() {
    D2D1_RECT_F panel = at_.panel();
    float left = panel.left + 28.0f;
    logo(bitmaps_.logo_about.Get(), left, panel.top + 26.0f, LOGO_ABOUT_W);
    text("Com Client", Font::Title, {panel.left + 134.0f, panel.top + 33.0f, panel.right, panel.top + 61.0f}, colors::TEXT);
    text(version::APP_VERSION, Font::Text, {panel.left + 134.0f, panel.top + 60.5f, panel.right, panel.top + 78.5f}, colors::SOFT);

    split_line(panel.left, panel.top + 110.0f, width_of(panel));
    float y = panel.top + 129.0f;
    for (const auto& [label, value] : state_.sysinfo.lines()) {
        text(label, Font::Text, {left, y, left + 100.0f, y + 18.0f}, colors::SOFT);
        text(value, Font::Text, {left + 100.0f, y, at_.about_copy().left - 12.0f, y + 18.0f}, colors::TEXT);
        y += 27.2f;
    }
    icon_button(Icon::Copy, at_.about_copy(), 17.0f, hovered(Hit::AboutCopy));

    split_line(panel.left, panel.top + 247.0f, width_of(panel));
    for (size_t i = 0; i < std::size(ABOUT_GROUPS); ++i) {
        text(ABOUT_GROUPS[i], Font::Text, at_.about_group(i), colors::SOFT);
    }
    for (size_t i = 0; i < std::size(ABOUT_LINKS); ++i) {
        button(at_.about_link(i), ABOUT_LINKS[i].label, BUTTON_NORMAL, hovered({Hit::AboutLink, i}));
    }
    text(version::DISCLAIMER, Font::Small, {left, panel.bottom - 36.5f, panel.right, panel.bottom - 20.0f}, colors::DIM);
}