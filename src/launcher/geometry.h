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

inline constexpr float FOOTER_H = 38.0f;
inline constexpr float SERVERS_TOP = 130.0f;
inline constexpr float SERVER_ROW_H = 64.0f;
inline constexpr float SERVER_ROW_STEP = 72.0f;

inline D2D1_RECT_F server_row_rect(size_t row, float w, float scroll) {
    return rect(20.0f, 136.0f + static_cast<float>(row) * SERVER_ROW_STEP - scroll, w - 40.0f, SERVER_ROW_H);
}

struct ServerEditorLayout {
    D2D1_RECT_F name;
    D2D1_RECT_F address;
    D2D1_RECT_F save;
    D2D1_RECT_F cancel;
};

inline ServerEditorLayout server_editor_layout(const D2D1_RECT_F& row) {
    float y = row.top + 15.0f;
    float cancel_x = row.right - 15.0f - 76.0f;
    float save_x = cancel_x - 8.0f - 76.0f;
    float field_w = (save_x - 12.0f - row.left - 15.0f - 8.0f) * 0.5f;
    return {rect(row.left + 15.0f, y, field_w, 34.0f), rect(row.left + 23.0f + field_w, y, field_w, 34.0f), rect(save_x, y, 76.0f, 34.0f), rect(cancel_x, y, 76.0f, 34.0f)};
}