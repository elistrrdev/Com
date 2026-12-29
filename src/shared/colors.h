#pragma once

namespace colors {

inline constexpr uint32_t PRIMARY = 0x759ee5;
inline constexpr uint32_t PRIMARY_HOVER = 0x8bafea;
inline constexpr uint32_t SECONDARY = 0x6f93d4;
inline constexpr uint32_t HIGHLIGHT = 0x9bb4e8;
inline constexpr uint32_t HIGHLIGHT_HOVER = 0xc3d5f7;
inline constexpr uint32_t INK = 0x0b1220;

inline constexpr uint32_t BASE = 0x0e1014;
inline constexpr uint32_t GLASS = 0x12151c;
inline constexpr uint32_t GLASS_HOVER = 0x232937;
inline constexpr uint32_t POPUP = 0x171b24;
inline constexpr uint32_t FIELD = 0x0b0d12;
inline constexpr uint32_t LINE = 0x394153;
inline constexpr uint32_t BUTTON = 0x2a3040;
inline constexpr uint32_t BUTTON_HOVER = 0x373e51;

inline constexpr uint32_t WHITE = 0xffffff;
inline constexpr uint32_t BLACK = 0x000000;
inline constexpr uint32_t TEXT = 0xf2f4f8;
inline constexpr uint32_t SOFT = 0xa3abbb;
inline constexpr uint32_t NOTE = 0x8f98a9;
inline constexpr uint32_t DIM = 0x7b8496;

inline constexpr uint32_t GREEN = 0x49c97b;
inline constexpr uint32_t RED = 0xd5555f;
inline constexpr uint32_t RED_HOVER = 0xe0666f;
inline constexpr uint32_t RED_TEXT = 0xef8b93;
inline constexpr uint32_t RED_DARK = 0x4a2127;
inline constexpr uint32_t RED_DARK_HOVER = 0x5c2a31;
inline constexpr uint32_t RED_DARK_TEXT = 0xffb3b9;

inline constexpr float GLASS_ALPHA = 0.78f;
inline constexpr float GLASS_HOVER_ALPHA = 0.88f;
inline constexpr float POPUP_ALPHA = 0.96f;
inline constexpr float HOVER_ALPHA = 0.1f;
inline constexpr float SPLIT_ALPHA = 0.07f;

constexpr uint32_t colorref(uint32_t hex) {
    return ((hex >> 16) & 0xff) | (hex & 0xff00) | ((hex & 0xff) << 16);
}

}