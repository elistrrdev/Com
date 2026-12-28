#pragma once

namespace colors {

inline constexpr uint32_t PRIMARY = 0x759ee5;
inline constexpr uint32_t SECONDARY = 0x6f93d4;
inline constexpr uint32_t HIGHLIGHT = 0x9bb4e8;

inline constexpr uint32_t BG_BASE = 0x0e1014;
inline constexpr uint32_t BG_SURFACE = 0x151820;
inline constexpr uint32_t BG_ELEVATED = 0x1c202a;
inline constexpr uint32_t BG_HOVER = 0x242936;
inline constexpr uint32_t BORDER = 0x262b38;
inline constexpr uint32_t BORDER_STRONG = 0x32394a;

inline constexpr uint32_t TEXT_PRIMARY = 0xf2f4f8;
inline constexpr uint32_t TEXT_MUTED = 0x8e95a5;
inline constexpr uint32_t TEXT_DIM = 0x636a7a;

inline constexpr uint32_t CLOSE_HOVER_BG = 0x2d1a1e;
inline constexpr uint32_t CLOSE_HOVER_BORDER = 0x5c3037;

constexpr uint32_t colorref(uint32_t hex) {
    return ((hex >> 16) & 0xff) | (hex & 0xff00) | ((hex & 0xff) << 16);
}

}