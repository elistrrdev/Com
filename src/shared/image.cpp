#include "shared/image.h"

#include "shared/inflate.h"

namespace {

constexpr uint8_t PNG_MAGIC[8] = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
constexpr uint64_t MAX_PIXELS = 64ull * 1024 * 1024;

struct Pass {
    uint32_t x0, y0, dx, dy;
};

constexpr Pass WHOLE[1] = {{0, 0, 1, 1}};
constexpr Pass ADAM7[7] = {{0, 0, 8, 8}, {4, 0, 8, 8}, {0, 4, 4, 8}, {2, 0, 4, 4}, {0, 2, 2, 4}, {1, 0, 2, 2}, {0, 1, 1, 2}};

uint32_t be32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) | (static_cast<uint32_t>(p[2]) << 8) | p[3];
}

uint32_t pass_size(uint32_t full, uint32_t start, uint32_t step) {
    return full > start ? (full - start + step - 1) / step : 0;
}

uint8_t paeth(int a, int b, int c) {
    int pa = std::abs(b - c);
    int pb = std::abs(a - c);
    int pc = std::abs(a + b - 2 * c);
    return static_cast<uint8_t>(pa <= pb && pa <= pc ? a : pb <= pc ? b : c);
}

bool unfilter(uint8_t filter, uint8_t* row, const uint8_t* prev, size_t stride, size_t bpp) {
    switch (filter) {
    case 0:
        return true;
    case 1:
        for (size_t i = bpp; i < stride; ++i) {
            row[i] = static_cast<uint8_t>(row[i] + row[i - bpp]);
        }
        return true;
    case 2:
        for (size_t i = 0; i < stride; ++i) {
            row[i] = static_cast<uint8_t>(row[i] + prev[i]);
        }
        return true;
    case 3:
        for (size_t i = 0; i < stride; ++i) {
            int left = i >= bpp ? row[i - bpp] : 0;
            row[i] = static_cast<uint8_t>(row[i] + (left + prev[i]) / 2);
        }
        return true;
    case 4:
        for (size_t i = 0; i < stride; ++i) {
            int left = i >= bpp ? row[i - bpp] : 0;
            int corner = i >= bpp ? prev[i - bpp] : 0;
            row[i] = static_cast<uint8_t>(row[i] + paeth(left, prev[i], corner));
        }
        return true;
    default:
        return false;
    }
}

void store_pixel(uint8_t* dst, const uint8_t* src, size_t channels) {
    bool color = channels >= 3;
    dst[0] = src[0];
    dst[1] = color ? src[1] : src[0];
    dst[2] = color ? src[2] : src[0];
    dst[3] = channels == 4 ? src[3] : channels == 2 ? src[1] : 255;
}

uint8_t to_byte(double v) {
    return static_cast<uint8_t>(std::clamp(std::round(v), 0.0, 255.0));
}

}

std::optional<RgbaImage> decode_png(std::span<const uint8_t> bytes) {
    if (bytes.size() < 33 || memcmp(bytes.data(), PNG_MAGIC, 8) != 0) {
        return std::nullopt;
    }
    RgbaImage img;
    size_t channels = 0;
    bool interlaced = false;
    Bytes packed;
    size_t pos = 8;
    while (bytes.size() - pos >= 12) {
        size_t len = be32(&bytes[pos]);
        const uint8_t* type = &bytes[pos + 4];
        if (len > bytes.size() - pos - 12) {
            return std::nullopt;
        }
        const uint8_t* data = type + 4;
        if (memcmp(type, "IHDR", 4) == 0 && len == 13) {
            img.width = be32(data);
            img.height = be32(data + 4);
            channels = data[9] == 6 ? 4 : data[9] == 2 ? 3 : data[9] == 4 ? 2 : data[9] == 0 ? 1 : 0;
            interlaced = data[12] == 1;
            if (data[8] != 8 || channels == 0) {
                return std::nullopt;
            }
        } else if (memcmp(type, "IDAT", 4) == 0) {
            packed.insert(packed.end(), data, data + len);
        } else if (memcmp(type, "IEND", 4) == 0) {
            break;
        }
        pos += len + 12;
    }
    uint64_t pixels = static_cast<uint64_t>(img.width) * img.height;
    if (channels == 0 || pixels == 0 || pixels > MAX_PIXELS || packed.size() < 3) {
        return std::nullopt;
    }

    std::span<const Pass> passes = interlaced ? std::span<const Pass>(ADAM7) : std::span<const Pass>(WHOLE);
    size_t expected = 0;
    for (const Pass& p : passes) {
        size_t w = pass_size(img.width, p.x0, p.dx);
        size_t h = pass_size(img.height, p.y0, p.dy);
        expected += w ? h * (1 + w * channels) : 0;
    }
    Bytes raw;
    raw.reserve(expected);
    inflate_raw(std::span<const uint8_t>(packed).subspan(2), raw, expected);
    if (raw.size() < expected) {
        return std::nullopt;
    }

    img.rgba.resize(static_cast<size_t>(pixels) * 4);
    uint8_t* line = raw.data();
    for (const Pass& p : passes) {
        size_t w = pass_size(img.width, p.x0, p.dx);
        size_t h = pass_size(img.height, p.y0, p.dy);
        if (w == 0) {
            continue;
        }
        size_t stride = w * channels;
        Bytes blank(stride);
        const uint8_t* prev = blank.data();
        for (size_t y = 0; y < h; ++y) {
            uint8_t* row = line + 1;
            if (!unfilter(line[0], row, prev, stride, channels)) {
                return std::nullopt;
            }
            uint8_t* dst = &img.rgba[((p.y0 + y * p.dy) * img.width + p.x0) * 4];
            for (size_t x = 0; x < w; ++x) {
                store_pixel(dst + x * p.dx * 4, row + x * channels, channels);
            }
            prev = row;
            line += stride + 1;
        }
    }
    return img;
}

Bytes downsample_to_bgra_premul(const RgbaImage& src, uint32_t dst_w, uint32_t dst_h) {
    size_t dw = std::max(dst_w, 1u);
    size_t dh = std::max(dst_h, 1u);
    size_t sw = src.width;
    size_t sh = src.height;
    double scale_x = static_cast<double>(sw) / static_cast<double>(dw);
    double scale_y = static_cast<double>(sh) / static_cast<double>(dh);
    Bytes out(dw * dh * 4);

    for (size_t dy = 0; dy < dh; ++dy) {
        double sy0 = static_cast<double>(dy) * scale_y;
        double sy1 = static_cast<double>(dy + 1) * scale_y;
        size_t iy0 = static_cast<size_t>(std::floor(sy0));
        size_t iy1 = std::min(static_cast<size_t>(std::ceil(sy1)), sh);

        for (size_t dx = 0; dx < dw; ++dx) {
            double sx0 = static_cast<double>(dx) * scale_x;
            double sx1 = static_cast<double>(dx + 1) * scale_x;
            size_t ix0 = static_cast<size_t>(std::floor(sx0));
            size_t ix1 = std::min(static_cast<size_t>(std::ceil(sx1)), sw);

            double acc_r = 0.0;
            double acc_g = 0.0;
            double acc_b = 0.0;
            double acc_a = 0.0;
            double weight_sum = 0.0;

            for (size_t sy = iy0; sy < iy1; ++sy) {
                double wy = std::min(sy1, static_cast<double>(sy + 1)) - std::max(sy0, static_cast<double>(sy));
                if (wy <= 0.0) {
                    continue;
                }
                const uint8_t* row = &src.rgba[sy * sw * 4];
                for (size_t sx = ix0; sx < ix1; ++sx) {
                    double wx = std::max(std::min(sx1, static_cast<double>(sx + 1)) - std::max(sx0, static_cast<double>(sx)), 0.0);
                    double w = wx * wy;
                    if (w <= 0.0) {
                        continue;
                    }
                    const uint8_t* px = row + sx * 4;
                    double a = px[3] / 255.0;
                    acc_r += (px[0] / 255.0) * a * w;
                    acc_g += (px[1] / 255.0) * a * w;
                    acc_b += (px[2] / 255.0) * a * w;
                    acc_a += a * w;
                    weight_sum += w;
                }
            }

            if (weight_sum > 0.0) {
                double inv = 255.0 / weight_sum;
                uint8_t pa = to_byte(acc_a * inv);
                uint8_t* px = &out[(dy * dw + dx) * 4];
                px[0] = std::min(to_byte(acc_b * inv), pa);
                px[1] = std::min(to_byte(acc_g * inv), pa);
                px[2] = std::min(to_byte(acc_r * inv), pa);
                px[3] = pa;
            }
        }
    }
    return out;
}

std::optional<Bytes> decode_png_bgra_sized(std::span<const uint8_t> bytes, uint32_t dst_w, uint32_t dst_h) {
    auto img = decode_png(bytes);
    if (!img) {
        return std::nullopt;
    }
    return downsample_to_bgra_premul(*img, dst_w, dst_h);
}

Cover cover_fit(float src_w, float src_h, float box_w, float box_h) {
    float scale = std::max(box_w / std::max(src_w, 1.0f), box_h / std::max(src_h, 1.0f));
    float w = src_w * scale;
    float h = src_h * scale;
    return {(box_w - w) * 0.5f, (box_h - h) * 0.5f, w, h};
}

Bytes blurred_cover(const RgbaImage& src, uint32_t w, uint32_t h, float margin, float sigma, uint32_t tint, float tint_alpha) {
    constexpr float CELL_SIGMA = 4.0f;
    constexpr int REACH = 12;
    constexpr uint8_t DITHER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

    float box_w = static_cast<float>(w) + margin * 2.0f;
    float box_h = static_cast<float>(h) + margin * 2.0f;
    Cover cover = cover_fit(static_cast<float>(src.width), static_cast<float>(src.height), box_w, box_h);
    float cell = std::max(sigma / CELL_SIGMA, 1.0f);
    int gw = std::max(static_cast<int>(std::round(cover.w / cell)), 2);
    int gh = std::max(static_cast<int>(std::round(cover.h / cell)), 2);
    Bytes scaled = downsample_to_bgra_premul(src, static_cast<uint32_t>(gw), static_cast<uint32_t>(gh));

    std::array<float, REACH * 2 + 1> kernel{};
    float sum = 0.0f;
    for (int i = -REACH; i <= REACH; ++i) {
        float d = static_cast<float>(i) * cell / sigma;
        kernel[static_cast<size_t>(i + REACH)] = std::exp(-0.5f * d * d);
        sum += kernel[static_cast<size_t>(i + REACH)];
    }
    std::vector<float> grid(scaled.begin(), scaled.end());
    auto blur = [&](int step_x, int step_y) {
        std::vector<float> out(grid.size());
        for (int y = 0; y < gh; ++y) {
            for (int x = 0; x < gw; ++x) {
                float* to = &out[static_cast<size_t>(y * gw + x) * 4];
                for (int i = -REACH; i <= REACH; ++i) {
                    int sx = std::clamp(x + i * step_x, 0, gw - 1);
                    int sy = std::clamp(y + i * step_y, 0, gh - 1);
                    const float* from = &grid[static_cast<size_t>(sy * gw + sx) * 4];
                    float weight = kernel[static_cast<size_t>(i + REACH)] / sum;
                    to[0] += from[0] * weight;
                    to[1] += from[1] * weight;
                    to[2] += from[2] * weight;
                }
            }
        }
        grid = std::move(out);
    };
    blur(1, 0);
    blur(0, 1);

    const float tints[3] = {static_cast<float>(tint & 0xff), static_cast<float>((tint >> 8) & 0xff), static_cast<float>((tint >> 16) & 0xff)};
    Bytes out(static_cast<size_t>(w) * h * 4);
    for (uint32_t y = 0; y < h; ++y) {
        float gy = std::clamp((static_cast<float>(y) + 0.5f + margin - cover.y) / cover.h * static_cast<float>(gh) - 0.5f, 0.0f, static_cast<float>(gh - 1));
        int y0 = std::min(static_cast<int>(gy), gh - 2);
        float fy = gy - static_cast<float>(y0);
        for (uint32_t x = 0; x < w; ++x) {
            float gx = std::clamp((static_cast<float>(x) + 0.5f + margin - cover.x) / cover.w * static_cast<float>(gw) - 0.5f, 0.0f, static_cast<float>(gw - 1));
            int x0 = std::min(static_cast<int>(gx), gw - 2);
            float fx = gx - static_cast<float>(x0);
            const float* top = &grid[static_cast<size_t>(y0 * gw + x0) * 4];
            const float* bottom = top + static_cast<size_t>(gw) * 4;
            float dither = (static_cast<float>(DITHER[y & 3][x & 3]) + 0.5f) / 16.0f;
            uint8_t* px = &out[(static_cast<size_t>(y) * w + x) * 4];
            for (int c = 0; c < 3; ++c) {
                float upper = top[c] + (top[c + 4] - top[c]) * fx;
                float lower = bottom[c] + (bottom[c + 4] - bottom[c]) * fx;
                float value = upper + (lower - upper) * fy;
                value += (tints[c] - value) * tint_alpha;
                px[c] = static_cast<uint8_t>(std::clamp(value + dither, 0.0f, 255.0f));
            }
            px[3] = 255;
        }
    }
    return out;
}