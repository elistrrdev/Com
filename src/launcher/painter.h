#pragma once

#include "launcher/geometry.h"
#include "launcher/icons.h"
#include "launcher/ui_state.h"
#include "shared/colors.h"

using Microsoft::WRL::ComPtr;

inline constexpr float NAV_LOGO_DIP = 40.0f;
inline constexpr float FOOTER_LOGO_DIP = 18.0f;
inline constexpr float SERVER_ICON_DIP = 44.0f;

struct TextFormats {
    ComPtr<IDWriteTextFormat> nav;
    ComPtr<IDWriteTextFormat> btn;
    ComPtr<IDWriteTextFormat> btn_left;
    ComPtr<IDWriteTextFormat> hero;
    ComPtr<IDWriteTextFormat> title;
    ComPtr<IDWriteTextFormat> section;
    ComPtr<IDWriteTextFormat> body;
    ComPtr<IDWriteTextFormat> body_bold;
    ComPtr<IDWriteTextFormat> body_center;
    ComPtr<IDWriteTextFormat> small_left;
    ComPtr<IDWriteTextFormat> small_right;
    ComPtr<IDWriteTextFormat> small_center;
    ComPtr<IDWriteTextFormat> tooltip;
    ComPtr<IDWriteTextFormat> code;
};

struct Bitmaps {
    ComPtr<ID2D1Bitmap> logo;
    ComPtr<ID2D1Bitmap> logo_grey;
    ComPtr<ID2D1Bitmap> wall;
    ComPtr<ID2D1Bitmap> banner;
    std::map<std::string, ComPtr<ID2D1Bitmap>> avatars;
    std::map<std::string, ComPtr<ID2D1Bitmap>> server_icons;
};

struct CodeGroup {
    float code_x = 0.0f;
    float code_w = 0.0f;
    float copy_x = 0.0f;
};

CodeGroup ms_code_group(IDWriteFactory* dwrite, IDWriteTextFormat* format, float modal_x, const std::string& code);

class Painter {
public:
    Painter(ID2D1RenderTarget* rt, ID2D1Factory* d2d, IDWriteFactory* dwrite, ID2D1SolidColorBrush* brush, const TextFormats& fmt, const Bitmaps& bitmaps, const UiState& state, float w, float h)
        : rt_(rt), canvas_{rt, d2d}, dwrite_(dwrite), brush_(brush), fmt_(fmt), bitmaps_(bitmaps), state_(state), w_(w), h_(h), footer_y_(h - 38.0f) {}

    void draw();

private:
    void draw_wallpaper();
    void draw_top_bar();
    void draw_footer();
    void draw_window_tooltip();

    void draw_home();
    void draw_hero();
    void draw_status_bar();
    void draw_release_card();

    void draw_servers();
    void draw_server_row(size_t index, const ServerEntry& server);
    void draw_server_editor(const ServerEditor& editor);

    void draw_settings();
    void draw_settings_game();
    void draw_settings_game_advanced();
    void draw_settings_launcher();
    void draw_settings_reset();
    void draw_scrollbar(float scroll, float max_scroll);
    void draw_presets_menu();
    void draw_choice_row(float y, const char* title, const char* desc, std::initializer_list<const char*> labels, uint8_t active, Hit::Kind hit);
    void draw_dir_row(float y, const char* title, const char* desc, const std::string& value, Hit open_hit, Hit reset_hit, Hit pick_hit);

    void draw_about();

    void draw_accounts_menu();
    void draw_ms_modal();
    void draw_qr_box(float mx, float my);
    void draw_toast(const ToastState& toast);

    ID2D1SolidColorBrush* brush(uint32_t hex, float a = 1.0f);
    void put_text(std::string_view s, const ComPtr<IDWriteTextFormat>& format, const D2D1_RECT_F& r, uint32_t hex, float a = 1.0f);
    void fill_rr(const D2D1_ROUNDED_RECT& r, uint32_t hex, float a = 1.0f);
    void stroke_rr(const D2D1_ROUNDED_RECT& r, uint32_t hex, float a = 1.0f, float line = 1.0f);
    ComPtr<ID2D1LinearGradientBrush> gradient(std::span<const D2D1_GRADIENT_STOP> stops, D2D1_POINT_2F from, D2D1_POINT_2F to);
    bool draw_avatar(const std::string& uuid, float x, float y);
    void button(float x, float y, float bw, float bh, std::string_view label, bool active, bool hovered, bool danger = false);
    void checkbox(float x, float y, std::string_view label, bool checked, bool hovered);
    void input_box(float x, float y, float bw, float bh, const std::string& value, std::string_view placeholder, TextField field);
    void section(std::string_view title, std::string_view desc, float y, float title_w, float desc_w);
    bool hovered(Hit hit) const { return state_.hover == hit; }

    ID2D1RenderTarget* rt_;
    icons::Canvas canvas_;
    IDWriteFactory* dwrite_;
    ID2D1SolidColorBrush* brush_;
    const TextFormats& fmt_;
    const Bitmaps& bitmaps_;
    const UiState& state_;
    float w_;
    float h_;
    float footer_y_;
};

constexpr D2D1_COLOR_F to_color(uint32_t hex, float a) {
    return {
        static_cast<float>((hex >> 16) & 0xff) / 255.0f,
        static_cast<float>((hex >> 8) & 0xff) / 255.0f,
        static_cast<float>(hex & 0xff) / 255.0f,
        a,
    };
}