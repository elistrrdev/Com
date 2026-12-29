#pragma once

#include "launcher/fonts.h"
#include "launcher/geometry.h"
#include "launcher/setting_rows.h"

struct ServerRowLayout {
    D2D1_RECT_F box;
    D2D1_RECT_F icon;
    D2D1_RECT_F text;
    D2D1_RECT_F status;
    D2D1_RECT_F play;
    D2D1_RECT_F edit;
    D2D1_RECT_F remove;
};

struct ServerEditorLayout {
    D2D1_RECT_F box;
    D2D1_RECT_F icon;
    D2D1_RECT_F name;
    D2D1_RECT_F address;
    D2D1_RECT_F save;
    D2D1_RECT_F cancel;
};

struct StatusLineLayout {
    D2D1_RECT_F box;
    D2D1_RECT_F text;
    D2D1_RECT_F button;
};

struct MemoryLayout {
    D2D1_RECT_F track;
    D2D1_RECT_F grab;
    D2D1_RECT_F field;
};

struct WindowSizeLayout {
    D2D1_RECT_F width;
    D2D1_RECT_F height;
    D2D1_RECT_F presets;
};

struct FolderLayout {
    D2D1_RECT_F path;
    D2D1_RECT_F reset;
    D2D1_RECT_F change;
};

struct ModalLayout {
    D2D1_RECT_F box;
    D2D1_RECT_F close;
    D2D1_RECT_F title;
    D2D1_RECT_F qr;
    D2D1_RECT_F code;
    D2D1_RECT_F copy;
    D2D1_RECT_F hint;
    D2D1_RECT_F link;
    D2D1_RECT_F left;
    D2D1_RECT_F error;
    D2D1_RECT_F retry;
};

struct ToastLayout {
    D2D1_RECT_F box;
    D2D1_RECT_F title;
    D2D1_RECT_F subtitle;
    D2D1_RECT_F close;
};

struct AboutLink {
    size_t group;
    AboutLinkId id;
    const char* label;
};

inline constexpr const char* TAB_LABELS[] = {"Home", "Servers", "Settings"};
inline constexpr const char* SETTINGS_LABELS[] = {"Game", "Launcher", "Reset", "About"};
inline constexpr const char* ABOUT_GROUPS[] = {"Community", "Help", "Logs"};
inline constexpr AboutLink ABOUT_LINKS[] = {
    {0, LINK_DISCORD, "Discord"},
    {0, LINK_GITHUB, "GitHub"},
    {1, LINK_DOCS, "Documentation"},
    {1, LINK_FAQ, "FAQ"},
    {1, LINK_SUPPORT, "Support"},
    {2, LINK_LATEST_LOG, "Latest log"},
    {2, LINK_LOG_FOLDER, "Log folder"},
};

class Layout {
public:
    Layout(const UiState& state, const Fonts& fonts, float w, float h) : state_(state), fonts_(fonts), w_(w), h_(h) {}

    float w() const { return w_; }
    float h() const { return h_; }

    D2D1_RECT_F tab(size_t index) const;
    D2D1_RECT_F account() const;
    D2D1_RECT_F minimize() const;
    D2D1_RECT_F close() const;

    D2D1_RECT_F menu() const;
    D2D1_RECT_F menu_anchor() const;
    D2D1_RECT_F menu_row(size_t index) const;
    size_t menu_count() const;
    D2D1_RECT_F account_remove(size_t index) const;
    D2D1_RECT_F account_add() const;

    D2D1_RECT_F launch() const;
    D2D1_RECT_F launch_main() const;
    D2D1_RECT_F launch_arrow() const;
    bool quick_visible() const;
    D2D1_RECT_F quick(size_t index) const;
    StatusLineLayout status_line() const;
    std::string report_label() const;

    D2D1_RECT_F server_add() const;
    D2D1_RECT_F server_refresh() const;
    D2D1_RECT_F server_version() const;
    D2D1_RECT_F server_view() const;
    ServerRowLayout server_row(size_t index) const;
    ServerEditorLayout server_editor() const;

    D2D1_RECT_F side() const;
    D2D1_RECT_F side_item(size_t index) const;
    D2D1_RECT_F advanced() const;
    D2D1_RECT_F panel() const;
    D2D1_RECT_F setting_row(size_t index) const;
    D2D1_RECT_F setting_switch(size_t index) const;
    D2D1_RECT_F setting_input(size_t index) const;
    D2D1_RECT_F setting_button(size_t index, std::string_view label) const;
    MemoryLayout memory(size_t index) const;
    WindowSizeLayout window_size(size_t index) const;
    FolderLayout folder(size_t index) const;
    D2D1_RECT_F choice_box(size_t index, const SettingRow& row) const;
    std::vector<D2D1_RECT_F> choices(size_t index, const SettingRow& row) const;

    D2D1_RECT_F about_copy() const;
    D2D1_RECT_F about_group(size_t group) const;
    D2D1_RECT_F about_link(size_t index) const;

    ModalLayout modal() const;
    ToastLayout toast(const ToastState& toast) const;

private:
    D2D1_RECT_F server_box(size_t row) const;
    D2D1_RECT_F control(size_t index, float right, float width) const;
    float button_width(std::string_view label, Font font = Font::Text) const;

    const UiState& state_;
    const Fonts& fonts_;
    float w_;
    float h_;
};