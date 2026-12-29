#include "launcher/layout.h"

namespace {

constexpr float BAR_TOP = 20.0f;
constexpr float BAR_H = 36.0f;
constexpr float TAB_GAP = 30.0f;
constexpr float BUTTON_PAD = 16.0f;

constexpr float LAUNCH_W = 424.0f;
constexpr float LAUNCH_H = 68.0f;
constexpr float LAUNCH_TOP = 322.0f;
constexpr float LAUNCH_ARROW_W = 64.0f;
constexpr float QUICK_TOP = 416.0f;
constexpr float QUICK_GAP = 12.0f;
constexpr float LINE_TOP = 408.0f;
constexpr float LINE_PAD = 14.0f;
constexpr float LINE_TEXT_MAX = 560.0f;
constexpr float LINE_BUTTON_H = 26.0f;

constexpr float MENU_GAP = 8.0f;
constexpr float ACCOUNT_MENU_W = 262.0f;
constexpr float ACCOUNT_MENU_LINE = 13.0f;
constexpr float PRESETS_MENU_W = 140.0f;
constexpr float REMOVE_H = 28.0f;

constexpr float SIDE_W = 172.0f;
constexpr float SIDE_ITEM_H = 40.0f;
constexpr float PANEL_X = 212.0f;
constexpr float PANEL_PAD = 20.0f;
constexpr float INPUT_W = 380.0f;
constexpr float SWITCH_W = 38.0f;
constexpr float SWITCH_H = 22.0f;
constexpr float CHOICE_PAD = 3.0f;
constexpr float CHOICE_TEXT_PAD = 14.0f;

constexpr float ABOUT_LABEL_W = 100.0f;
constexpr float ABOUT_BUTTON_W = 150.0f;
constexpr float ABOUT_GAP = 8.0f;

constexpr float MODAL_W = 360.0f;
constexpr float MODAL_H = 398.0f;
constexpr float MODAL_TOP = 92.0f;
constexpr float QR_BOX = 174.0f;
constexpr float COPY_GAP = 12.0f;
constexpr float COPY_ICON = 17.0f;

constexpr float TOAST_W = 300.0f;
constexpr float TOAST_TEXT_W = 214.0f;

float center(float outer_top, float outer_h, float inner_h) {
    return outer_top + (outer_h - inner_h) * 0.5f;
}

}

float Layout::button_width(std::string_view label, Font font) const {
    return fonts_.width(font, label) + BUTTON_PAD * 2.0f;
}

D2D1_RECT_F Layout::tab(size_t index) const {
    float x = EDGE;
    for (size_t i = 0; i < index; ++i) {
        x += fonts_.width(Font::Nav, TAB_LABELS[i]) + TAB_GAP;
    }
    return rect(x, BAR_TOP, fonts_.width(Font::Nav, TAB_LABELS[index]), BAR_H);
}

D2D1_RECT_F Layout::close() const {
    return rect(w_ - 16.0f - ICON_BUTTON, BAR_TOP, ICON_BUTTON, BAR_H);
}

D2D1_RECT_F Layout::minimize() const {
    return rect(close().left - 4.0f - ICON_BUTTON, BAR_TOP, ICON_BUTTON, BAR_H);
}

D2D1_RECT_F Layout::account() const {
    const Account* active = state_.accounts.active();
    float width = active ? 8.0f + HEAD_SIZE + 10.0f + fonts_.width(Font::Text, active->username) + 10.0f + 12.0f + 12.0f : 8.0f + 18.0f + 10.0f + fonts_.width(Font::Text, "Sign in") + 12.0f;
    float right = minimize().left - 14.0f;
    return rect(right - width, BAR_TOP, width, BAR_H);
}

size_t Layout::menu_count() const {
    switch (state_.menu) {
    case Menu::Accounts:
        return state_.accounts.accounts.size();
    case Menu::LaunchVersion:
    case Menu::ServersVersion:
        return std::size(VERSIONS);
    case Menu::Presets:
        return std::size(RES_PRESETS);
    default:
        return 0;
    }
}

D2D1_RECT_F Layout::menu_anchor() const {
    switch (state_.menu) {
    case Menu::Accounts:
        return account();
    case Menu::LaunchVersion:
        return launch_arrow();
    case Menu::ServersVersion:
        return server_version();
    case Menu::Presets: {
        std::vector<SettingRow> rows = setting_rows(state_);
        for (size_t i = 0; i < rows.size(); ++i) {
            if (rows[i].control == SettingRow::Control::WindowSize) {
                return window_size(i).presets;
            }
        }
        return {};
    }
    default:
        return {};
    }
}

D2D1_RECT_F Layout::menu() const {
    float count = static_cast<float>(menu_count());
    D2D1_RECT_F anchor = menu_anchor();
    float top = anchor.bottom + MENU_GAP;
    switch (state_.menu) {
    case Menu::Accounts:
        return rect(anchor.right + 4.0f - ACCOUNT_MENU_W, anchor.bottom + 6.0f, ACCOUNT_MENU_W, MENU_PAD * 2.0f + (count + 1.0f) * MENU_ROW_H + ACCOUNT_MENU_LINE);
    case Menu::LaunchVersion:
        return rect(launch().left, top, LAUNCH_W, MENU_PAD * 2.0f + count * MENU_ROW_H);
    case Menu::ServersVersion:
        return rect(anchor.left, top, width_of(anchor), MENU_PAD * 2.0f + count * MENU_SMALL_ROW_H);
    case Menu::Presets:
        return rect(anchor.right - PRESETS_MENU_W, top, PRESETS_MENU_W, MENU_PAD * 2.0f + count * MENU_SMALL_ROW_H);
    default:
        return {};
    }
}

D2D1_RECT_F Layout::menu_row(size_t index) const {
    D2D1_RECT_F box = menu();
    float row_h = state_.menu == Menu::Accounts || state_.menu == Menu::LaunchVersion ? MENU_ROW_H : MENU_SMALL_ROW_H;
    return rect(box.left + MENU_PAD, box.top + MENU_PAD + static_cast<float>(index) * row_h, width_of(box) - MENU_PAD * 2.0f, row_h);
}

D2D1_RECT_F Layout::account_remove(size_t index) const {
    D2D1_RECT_F row = menu_row(index);
    float width = state_.removing_account(index) ? fonts_.width(Font::Text, "Remove?") + 20.0f : REMOVE_H;
    return rect(row.right - 6.0f - width, center(row.top, MENU_ROW_H, REMOVE_H), width, REMOVE_H);
}

D2D1_RECT_F Layout::account_add() const {
    D2D1_RECT_F row = menu_row(menu_count());
    row.top += ACCOUNT_MENU_LINE;
    row.bottom += ACCOUNT_MENU_LINE;
    return row;
}

D2D1_RECT_F Layout::launch() const {
    return rect((w_ - LAUNCH_W) * 0.5f, LAUNCH_TOP, LAUNCH_W, LAUNCH_H);
}

D2D1_RECT_F Layout::launch_main() const {
    D2D1_RECT_F r = launch();
    r.right -= LAUNCH_ARROW_W;
    return r;
}

D2D1_RECT_F Layout::launch_arrow() const {
    D2D1_RECT_F r = launch();
    r.left = r.right - LAUNCH_ARROW_W;
    return r;
}

bool Layout::quick_visible() const {
    return state_.hero_state == HeroState::Idle || state_.hero_state == HeroState::Running;
}

D2D1_RECT_F Layout::quick(size_t index) const {
    float count = static_cast<float>(state_.quick_count());
    float width = count * QUICK_BOX + (count - 1.0f) * QUICK_GAP;
    return rect((w_ - width) * 0.5f + static_cast<float>(index) * (QUICK_BOX + QUICK_GAP), QUICK_TOP, QUICK_BOX, QUICK_BOX);
}

std::string Layout::report_label() const {
    return state_.hero_state == HeroState::Crashed ? "Open crash report" : "Open log";
}

StatusLineLayout Layout::status_line() const {
    bool has_button = state_.hero_failed() && !state_.report_file.empty();
    float button_w = has_button ? fonts_.width(Font::Text, report_label()) + 24.0f : 0.0f;
    float text_w = std::min(std::ceil(fonts_.width(Font::Text, state_.status_text)) + 1.0f, LINE_TEXT_MAX);
    float text_h = fonts_.height(Font::Text, state_.status_text, text_w);
    float width = LINE_PAD + text_w + LINE_PAD + (has_button ? button_w + 5.0f : 0.0f);
    float height = std::max(CONTROL_H, text_h + 16.0f);
    D2D1_RECT_F box = rect((w_ - width) * 0.5f, LINE_TOP, width, height);
    return {
        box,
        rect(box.left + LINE_PAD, box.top, text_w, height),
        has_button ? rect(box.right - 5.0f - button_w, center(box.top, height, LINE_BUTTON_H), button_w, LINE_BUTTON_H) : D2D1_RECT_F{},
    };
}

D2D1_RECT_F Layout::server_add() const {
    return rect(EDGE, CONTENT_TOP, button_width("Add server", Font::Strong) + 15.0f + 9.0f, CONTROL_H);
}

D2D1_RECT_F Layout::server_refresh() const {
    return rect(server_add().right + 8.0f, CONTENT_TOP, ICON_BUTTON, CONTROL_H);
}

D2D1_RECT_F Layout::server_version() const {
    float width = button_width("Play with " + state_.settings.selected_version) + 12.0f + 9.0f;
    return rect(w_ - EDGE - width, CONTENT_TOP, width, CONTROL_H);
}

D2D1_RECT_F Layout::server_view() const {
    return {0.0f, SERVERS_TOP, w_, h_ - EDGE};
}

D2D1_RECT_F Layout::server_box(size_t row) const {
    return rect(EDGE, SERVERS_TOP + static_cast<float>(row) * SERVER_ROW_STEP - state_.scroll_servers, w_ - EDGE * 2.0f, SERVER_ROW_H);
}

ServerRowLayout Layout::server_row(size_t index) const {
    ServerRowLayout out{};
    out.box = server_box(state_.server_row(index));
    out.icon = rect(out.box.left + 10.0f, out.box.top + 10.0f, SERVER_ICON, SERVER_ICON);
    float remove_w = state_.removing_server(index) ? fonts_.width(Font::Text, "Remove?") + 24.0f : ICON_BUTTON;
    float remove_h = state_.removing_server(index) ? CONTROL_H : ICON_BUTTON;
    out.remove = rect(out.box.right - 14.0f - remove_w, center(out.box.top, SERVER_ROW_H, remove_h), remove_w, remove_h);
    out.edit = rect(out.remove.left - 2.0f - ICON_BUTTON, center(out.box.top, SERVER_ROW_H, ICON_BUTTON), ICON_BUTTON, ICON_BUTTON);
    bool hovered = state_.hover.index == index && state_.hover.kind >= Hit::SrvRow && state_.hover.kind <= Hit::SrvDelete;
    float status_right = out.edit.left - 22.0f;
    if (hovered) {
        float play_w = button_width("Play", Font::Strong) + 12.0f + 9.0f;
        out.play = rect(out.edit.left - 14.0f - play_w, center(out.box.top, SERVER_ROW_H, CONTROL_H), play_w, CONTROL_H);
        status_right = out.play.left - 22.0f;
    }
    out.status = {status_right - 150.0f, out.box.top, status_right, out.box.bottom};
    out.text = {out.icon.right + 14.0f, out.box.top, out.status.left, out.box.bottom};
    return out;
}

ServerEditorLayout Layout::server_editor() const {
    ServerEditorLayout out{};
    out.box = server_box(state_.server_editor ? state_.server_editor->index.value_or(0) : 0);
    out.icon = rect(out.box.left + 10.0f, out.box.top + 10.0f, SERVER_ICON, SERVER_ICON);
    float y = center(out.box.top, SERVER_ROW_H, CONTROL_H);
    float cancel_w = button_width("Cancel");
    float save_w = button_width("Save", Font::Strong);
    out.cancel = rect(out.box.right - 14.0f - cancel_w, y, cancel_w, CONTROL_H);
    out.save = rect(out.cancel.left - 14.0f - save_w, y, save_w, CONTROL_H);
    float left = out.icon.right + 14.0f;
    float field_w = (out.save.left - 14.0f - left - 14.0f) * 0.5f;
    out.name = rect(left, y, field_w, CONTROL_H);
    out.address = rect(left + field_w + 14.0f, y, field_w, CONTROL_H);
    return out;
}

D2D1_RECT_F Layout::side() const {
    return {EDGE, CONTENT_TOP, EDGE + SIDE_W, h_ - EDGE};
}

D2D1_RECT_F Layout::side_item(size_t index) const {
    return rect(EDGE + 8.0f, CONTENT_TOP + 8.0f + static_cast<float>(index) * SIDE_ITEM_H, SIDE_W - 16.0f, SIDE_ITEM_H);
}

D2D1_RECT_F Layout::advanced() const {
    D2D1_RECT_F box = side();
    return rect(box.right - 16.0f - SWITCH_W, box.bottom - 18.0f - SWITCH_H, SWITCH_W, SWITCH_H);
}

D2D1_RECT_F Layout::panel() const {
    return {PANEL_X, CONTENT_TOP, w_ - EDGE, h_ - EDGE};
}

D2D1_RECT_F Layout::setting_row(size_t index) const {
    D2D1_RECT_F box = panel();
    float row_h = setting_row_height(state_.settings_sub);
    return rect(box.left, box.top + static_cast<float>(index) * row_h - state_.scroll_settings, width_of(box), row_h);
}

D2D1_RECT_F Layout::control(size_t index, float right, float width) const {
    D2D1_RECT_F row = setting_row(index);
    return rect(right - width, center(row.top, height_of(row), CONTROL_H), width, CONTROL_H);
}

D2D1_RECT_F Layout::setting_switch(size_t index) const {
    D2D1_RECT_F row = setting_row(index);
    return rect(row.right - PANEL_PAD - SWITCH_W, center(row.top, height_of(row), SWITCH_H), SWITCH_W, SWITCH_H);
}

D2D1_RECT_F Layout::setting_input(size_t index) const {
    return control(index, panel().right - PANEL_PAD, INPUT_W);
}

D2D1_RECT_F Layout::setting_button(size_t index, std::string_view label) const {
    return control(index, panel().right - PANEL_PAD, button_width(label));
}

MemoryLayout Layout::memory(size_t index) const {
    D2D1_RECT_F field = control(index, panel().right - PANEL_PAD, 92.0f);
    float y = mid_y(field);
    D2D1_RECT_F track = {field.left - 16.0f - 330.0f, y - 3.0f, field.left - 16.0f, y + 3.0f};
    return {track, {track.left - 8.0f, y - 14.0f, track.right + 8.0f, y + 14.0f}, field};
}

WindowSizeLayout Layout::window_size(size_t index) const {
    WindowSizeLayout out{};
    out.presets = control(index, panel().right - PANEL_PAD, button_width("Presets") + 12.0f + 9.0f);
    out.height = control(index, out.presets.left - 12.0f, 72.0f);
    out.width = control(index, out.height.left - 31.0f, 72.0f);
    return out;
}

FolderLayout Layout::folder(size_t index) const {
    FolderLayout out{};
    out.change = control(index, panel().right - PANEL_PAD, button_width("Change"));
    out.reset = control(index, out.change.left - 12.0f, ICON_BUTTON);
    out.path = control(index, out.reset.left - 12.0f, 264.0f);
    return out;
}

std::vector<D2D1_RECT_F> Layout::choices(size_t index, const SettingRow& row) const {
    std::vector<D2D1_RECT_F> out(row.choices.size());
    float right = panel().right - PANEL_PAD - CHOICE_PAD;
    for (size_t i = out.size(); i-- > 0;) {
        float width = fonts_.width(i == row.active ? Font::Strong : Font::Text, row.choices[i]) + CHOICE_TEXT_PAD * 2.0f;
        out[i] = control(index, right, width);
        out[i].top += CHOICE_PAD;
        out[i].bottom -= CHOICE_PAD;
        right -= width;
    }
    return out;
}

D2D1_RECT_F Layout::choice_box(size_t index, const SettingRow& row) const {
    float right = panel().right - PANEL_PAD;
    return control(index, right, right - choices(index, row).front().left + CHOICE_PAD);
}

D2D1_RECT_F Layout::about_copy() const {
    return rect(panel().right - 20.0f - ICON_BUTTON, CONTENT_TOP + 123.0f, ICON_BUTTON, ICON_BUTTON);
}

D2D1_RECT_F Layout::about_group(size_t group) const {
    return rect(panel().left + 28.0f, CONTENT_TOP + 268.0f + static_cast<float>(group) * (CONTROL_H + ABOUT_GAP), ABOUT_LABEL_W, CONTROL_H);
}

D2D1_RECT_F Layout::about_link(size_t index) const {
    float column = 0.0f;
    for (size_t i = 0; i < index; ++i) {
        column += ABOUT_LINKS[i].group == ABOUT_LINKS[index].group ? 1.0f : 0.0f;
    }
    D2D1_RECT_F label = about_group(ABOUT_LINKS[index].group);
    return rect(label.right + column * (ABOUT_BUTTON_W + ABOUT_GAP), label.top, ABOUT_BUTTON_W, CONTROL_H);
}

ModalLayout Layout::modal() const {
    ModalLayout out{};
    out.box = rect((w_ - MODAL_W) * 0.5f, MODAL_TOP, MODAL_W, MODAL_H);
    float x = out.box.left;
    float y = out.box.top;
    out.close = rect(out.box.right - 9.0f - ICON_BUTTON, y + 9.0f, ICON_BUTTON, ICON_BUTTON);
    out.title = rect(x, y + 29.0f, MODAL_W, 26.0f);
    out.qr = rect(x + (MODAL_W - QR_BOX) * 0.5f, y + 77.0f, QR_BOX, QR_BOX);
    float code_w = fonts_.width(Font::Code, state_.ms_code);
    float code_x = x + (MODAL_W - code_w - COPY_GAP - COPY_ICON) * 0.5f;
    out.code = rect(code_x, y + 269.0f, code_w + 1.0f, 30.0f);
    out.copy = rect(code_x + code_w + COPY_GAP - 8.0f, y + 268.0f, COPY_ICON + 16.0f, 32.0f);
    out.hint = rect(x, y + 307.0f, MODAL_W, 18.0f);
    float link_w = 220.0f;
    out.link = rect(x + (MODAL_W - link_w) * 0.5f, y + 325.0f, link_w, 19.0f);
    out.left = rect(x, y + 355.0f, MODAL_W, 17.0f);
    out.error = rect(x + 28.0f, y + 263.0f, MODAL_W - 56.0f, 64.0f);
    float retry_w = button_width("Retry", Font::Strong);
    out.retry = rect(x + (MODAL_W - retry_w) * 0.5f, y + 339.0f, retry_w, CONTROL_H);
    return out;
}

ToastLayout Layout::toast(const ToastState& toast) const {
    float note_h = toast.subtitle.empty() ? 0.0f : std::max(fonts_.height(Font::Small, toast.subtitle, TOAST_TEXT_W), 16.0f) + 1.0f;
    float height = 26.0f + 18.0f + note_h;
    D2D1_RECT_F box = rect(w_ - EDGE - TOAST_W, h_ - EDGE - height, TOAST_W, height);
    float x = box.left + 45.0f;
    return {
        box,
        rect(x, box.top + 13.0f, TOAST_TEXT_W, 18.0f),
        rect(x, box.top + 31.0f, TOAST_TEXT_W, note_h),
        rect(box.right - 8.0f - 28.0f, mid_y(box) - 14.0f, 28.0f, 28.0f),
    };
}