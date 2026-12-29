#pragma once

#include "shared/text.h"

struct RgbaImage {
    uint32_t width = 0;
    uint32_t height = 0;
    Bytes rgba;
};

std::optional<RgbaImage> decode_png(std::span<const uint8_t> bytes);
Bytes downsample_to_bgra_premul(const RgbaImage& src, uint32_t dst_w, uint32_t dst_h);
struct Cover {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
};

Cover cover_fit(float src_w, float src_h, float box_w, float box_h);
Bytes blurred_cover(const RgbaImage& src, uint32_t w, uint32_t h, float margin, float sigma, uint32_t tint, float tint_alpha);
std::optional<Bytes> decode_png_bgra_sized(std::span<const uint8_t> bytes, uint32_t dst_w, uint32_t dst_h);