#pragma once

inline constexpr int BASE_WIDTH = 960;
inline constexpr int BASE_HEIGHT = 600;
inline constexpr float WINDOW_RADIUS = 8.0f;

inline constexpr float EDGE = 28.0f;
inline constexpr float CONTENT_TOP = 84.0f;
inline constexpr float RADIUS = 8.0f;
inline constexpr float BUTTON_RADIUS = 6.0f;
inline constexpr float ITEM_RADIUS = 5.0f;
inline constexpr float CONTROL_H = 34.0f;
inline constexpr float ICON_BUTTON = 36.0f;
inline constexpr float HEAD_SIZE = 22.0f;

inline constexpr float LOGO_HOME_W = 176.0f;
inline constexpr float LOGO_ABOUT_W = 84.0f;

inline constexpr float MENU_PAD = 7.0f;
inline constexpr float MENU_ROW_H = 42.0f;
inline constexpr float MENU_SMALL_ROW_H = 34.0f;

inline constexpr float SERVERS_TOP = 130.0f;
inline constexpr float SERVER_ROW_H = 64.0f;
inline constexpr float SERVER_ROW_STEP = 72.0f;
inline constexpr float SERVER_ICON = 44.0f;
inline constexpr float QUICK_BOX = 52.0f;
inline constexpr float QUICK_ICON = 42.0f;
inline constexpr size_t QUICK_MAX = 5;

inline constexpr float SETTING_ROW_H = 62.0f;
inline constexpr float RESET_ROW_H = 54.0f;
inline constexpr float SETTINGS_VIEW_H = static_cast<float>(BASE_HEIGHT) - CONTENT_TOP - EDGE;

inline D2D1_POINT_2F pt(float x, float y) {
    return {x, y};
}

inline D2D1_RECT_F rect(float x, float y, float w, float h) {
    return {x, y, x + w, y + h};
}

inline bool inside(float x, float y, const D2D1_RECT_F& r) {
    return x >= r.left && x < r.right && y >= r.top && y < r.bottom;
}

inline float width_of(const D2D1_RECT_F& r) {
    return r.right - r.left;
}

inline float height_of(const D2D1_RECT_F& r) {
    return r.bottom - r.top;
}

inline float mid_x(const D2D1_RECT_F& r) {
    return (r.left + r.right) * 0.5f;
}

inline float mid_y(const D2D1_RECT_F& r) {
    return (r.top + r.bottom) * 0.5f;
}