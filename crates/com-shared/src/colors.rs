pub const PRIMARY: u32 = 0x759ee5;
pub const SECONDARY: u32 = 0x6f93d4;
pub const HIGHLIGHT: u32 = 0x9bb4e8;

pub const BG_BASE: u32 = 0x0e1014;
pub const BG_SURFACE: u32 = 0x151820;
pub const BG_ELEVATED: u32 = 0x1c202a;
pub const BG_HOVER: u32 = 0x242936;
pub const BORDER: u32 = 0x262b38;
pub const BORDER_STRONG: u32 = 0x32394a;

pub const TEXT_PRIMARY: u32 = 0xf2f4f8;
pub const TEXT_MUTED: u32 = 0x8e95a5;
pub const TEXT_DIM: u32 = 0x636a7a;

pub const CLOSE_HOVER_BG: u32 = 0x2d1a1e;
pub const CLOSE_HOVER_BORDER: u32 = 0x5c3037;

pub const fn rgb_bytes(hex: u32) -> (u8, u8, u8) {
    (((hex >> 16) & 0xff) as u8, ((hex >> 8) & 0xff) as u8, (hex & 0xff) as u8)
}

pub const fn colorref(hex: u32) -> u32 {
    let (r, g, b) = rgb_bytes(hex);
    (r as u32) | ((g as u32) << 8) | ((b as u32) << 16)
}