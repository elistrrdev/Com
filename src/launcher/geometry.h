#pragma once

inline constexpr int BASE_WIDTH = 960;
inline constexpr int BASE_HEIGHT = 600;

inline D2D1_POINT_2F pt(float x, float y) {
    return {x, y};
}

inline D2D1_RECT_F rect(float x, float y, float w, float h) {
    return {x, y, x + w, y + h};
}

inline D2D1_ROUNDED_RECT rrect(float x, float y, float w, float h, float r) {
    return {{x + 0.5f, y + 0.5f, x + w - 0.5f, y + h - 0.5f}, r, r};
}

inline bool inside(float x, float y, const D2D1_RECT_F& r) {
    return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
}

inline D2D1_RECT_F ram_slider_rect(float w, float scroll) {
    return rect(320.0f, 152.0f - scroll, w - 420.0f, 22.0f);
}