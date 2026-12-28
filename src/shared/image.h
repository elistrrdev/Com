#pragma once

#include "shared/text.h"

struct RgbaImage {
    uint32_t width = 0;
    uint32_t height = 0;
    Bytes rgba;
};

std::optional<RgbaImage> decode_png(std::span<const uint8_t> bytes);
Bytes downsample_to_bgra_premul(const RgbaImage& src, uint32_t dst_w, uint32_t dst_h);
std::optional<Bytes> decode_png_bgra_sized(std::span<const uint8_t> bytes, uint32_t dst_w, uint32_t dst_h);