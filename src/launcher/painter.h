#pragma once

#include "launcher/icons.h"
#include "launcher/layout.h"
#include "launcher/motion.h"
#include "shared/colors.h"

struct ServerIcon {
    Microsoft::WRL::ComPtr<ID2D1Bitmap> row;
    Microsoft::WRL::ComPtr<ID2D1Bitmap> quick;
};

struct Bitmaps {
    Microsoft::WRL::ComPtr<ID2D1Bitmap> logo_home;
    Microsoft::WRL::ComPtr<ID2D1Bitmap> logo_about;
    Microsoft::WRL::ComPtr<ID2D1Bitmap> wall;
    Microsoft::WRL::ComPtr<ID2D1Bitmap> wall_blurred;
    std::map<std::string, Microsoft::WRL::ComPtr<ID2D1Bitmap>> avatars;
    std::map<std::string, ServerIcon> server_icons;
};

struct ButtonStyle {
    uint32_t fill;
    uint32_t hover;
    uint32_t text;
    Font font;
};

inline constexpr ButtonStyle BUTTON_NORMAL = {colors::BUTTON, colors::BUTTON_HOVER, colors::TEXT, Font::Text};
inline constexpr ButtonStyle BUTTON_PRIMARY = {colors::PRIMARY, colors::PRIMARY_HOVER, colors::INK, Font::Strong};
inline constexpr ButtonStyle BUTTON_RED = {colors::RED, colors::RED_HOVER, colors::WHITE, Font::Text};
inline constexpr ButtonStyle BUTTON_RED_DARK = {colors::RED_DARK, colors::RED_DARK_HOVER, colors::RED_DARK_TEXT, Font::Text};

inline constexpr float LOGO_IMAGE = 1024.0f;
inline constexpr float LOGO_X = 60.0f;
inline constexpr float LOGO_Y = 190.0f;
inline constexpr float LOGO_W = 920.0f;
inline constexpr float ICON_LINE = 1.6f;
inline constexpr float ICON_LINE_BOLD = 2.1f;

inline constexpr auto ALIGN_LEFT = DWRITE_TEXT_ALIGNMENT_LEADING;
inline constexpr auto ALIGN_CENTER = DWRITE_TEXT_ALIGNMENT_CENTER;
inline constexpr auto ALIGN_RIGHT = DWRITE_TEXT_ALIGNMENT_TRAILING;

class Painter {
public:
    Painter(ID2D1RenderTarget* rt, ID2D1SolidColorBrush* brush, const Fonts& fonts, const IconSet& icons, const Bitmaps& bitmaps, const UiState& state, Motion* motion, float w, float h, float scale)
        : rt_(rt), brush_(brush), fonts_(fonts), icons_(icons), bitmaps_(bitmaps), state_(state), motion_(motion), at_(state, fonts, w, h), scale_(scale), line_(std::max(std::floor(scale), 1.0f) / scale) {}

    void draw();

private:
    void draw_page();
    void draw_wallpaper();
    void draw_sharp_wallpaper(const D2D1_RECT_F& window);
    void draw_top_bar();
    void draw_menu();
    void draw_accounts_menu();

    void draw_home();
    void draw_launch_button();
    void draw_launch_label(const std::string& label, std::optional<Icon> icon, float icon_size, uint32_t ink);
    void draw_quick_servers();
    void draw_quick_tip(size_t index);
    void draw_status_line();

    void draw_servers();
    void draw_server_row(size_t index, const ServerEntry& server);
    void draw_server_editor(const ServerEditor& editor);
    void draw_server_icon(const std::string& icon, const D2D1_RECT_F& r, bool quick);

    void draw_settings();
    void draw_side();
    void draw_advanced();
    void draw_panel();
    void draw_setting(size_t index, const SettingRow& row);
    void draw_memory(size_t index);
    void draw_window_size(size_t index);
    void draw_choices(size_t index, const SettingRow& row);
    void draw_folder(size_t index, const SettingRow& row);
    void draw_about();

    void draw_modal_shade();
    void draw_modal();
    void draw_qr(const D2D1_RECT_F& box);
    void draw_toast();

    void moved(D2D1_POINT_2F by, float alpha, void (Painter::*draw)());
    void transition(Motion::Part part, bool visible, D2D1_POINT_2F way, void (Painter::*draw)());
    float follow(size_t key, float target) { return motion_ ? motion_->follow(key, target) : target; }

    float snap(float v) const { return std::round(v * scale_) / scale_; }
    D2D1_RECT_F snap(const D2D1_RECT_F& r) const { return {snap(r.left), snap(r.top), snap(r.right), snap(r.bottom)}; }
    ID2D1SolidColorBrush* brush(uint32_t hex, float a = 1.0f);
    void fill(const D2D1_RECT_F& r, float radius, uint32_t hex, float a = 1.0f);
    void outline(const D2D1_RECT_F& r, float radius, uint32_t hex, float a = 1.0f);
    void split_line(float x, float y, float w);
    void glass(const D2D1_RECT_F& r, float radius = RADIUS, bool hover = false);
    void popup(const D2D1_RECT_F& r);
    void bitmap(ID2D1Bitmap* image, const D2D1_RECT_F& r, float radius, D2D1_BITMAP_INTERPOLATION_MODE mode);
    void logo(ID2D1Bitmap* image, float x, float y, float w);
    void text(std::string_view s, Font font, const D2D1_RECT_F& r, uint32_t hex, DWRITE_TEXT_ALIGNMENT align = ALIGN_LEFT, bool wrap = false, float a = 1.0f);
    void icon(Icon id, float cx, float cy, float size, uint32_t hex, float a = 1.0f, float line = ICON_LINE);
    void arrow_down(float cx, float cy, float size, uint32_t hex, float a = 1.0f, float line = ICON_LINE);
    void icon_button(Icon id, const D2D1_RECT_F& r, float size, bool hover);
    void button(const D2D1_RECT_F& r, std::string_view label, const ButtonStyle& style, bool hover);
    void toggle(const D2D1_RECT_F& r, bool on, bool hover, Hit::Kind key);
    void input(const D2D1_RECT_F& r, const std::string& value, std::string_view placeholder, TextField field, std::string_view unit = {});
    void head(const std::string& uuid, float x, float y, uint32_t fallback);
    void clip(const D2D1_RECT_F& r) { rt_->PushAxisAlignedClip(snap(r), D2D1_ANTIALIAS_MODE_ALIASED); }
    void unclip() { rt_->PopAxisAlignedClip(); }
    void scrollbar(const D2D1_RECT_F& view, float x, float scroll, float max_scroll);
    bool hovered(Hit hit) const { return state_.hover == hit; }

    ID2D1RenderTarget* rt_;
    ID2D1SolidColorBrush* brush_;
    const Fonts& fonts_;
    const IconSet& icons_;
    const Bitmaps& bitmaps_;
    const UiState& state_;
    Motion* motion_;
    Layout at_;
    float scale_;
    float line_;
    float alpha_ = 1.0f;
};

std::string ping_label(const ServerEntry& server);
std::string plain_name(const std::string& name);

constexpr float mix(float from, float to, float part) {
    return from + (to - from) * part;
}

D2D1_RECT_F mix(const D2D1_RECT_F& from, const D2D1_RECT_F& to, float part);
uint32_t mix_color(uint32_t from, uint32_t to, float part);

constexpr D2D1_COLOR_F to_color(uint32_t hex, float a) {
    return {
        static_cast<float>((hex >> 16) & 0xff) / 255.0f,
        static_cast<float>((hex >> 8) & 0xff) / 255.0f,
        static_cast<float>(hex & 0xff) / 255.0f,
        a,
    };
}