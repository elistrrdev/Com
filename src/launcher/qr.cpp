#include "launcher/qr.h"

namespace qr {

namespace {

constexpr int MAX_VERSION = 40;

constexpr uint8_t EC_PER_BLOCK[MAX_VERSION + 1] = {
    0, 10, 16, 26, 18, 24, 16, 18, 22, 22, 26, 30, 22, 22, 24, 24, 28, 28, 26, 26, 26,
    26, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28};

constexpr uint8_t BLOCKS[MAX_VERSION + 1] = {
    0, 1, 1, 1, 2, 2, 4, 4, 4, 5, 5, 5, 8, 9, 9, 10, 10, 11, 13, 14, 16,
    17, 17, 18, 20, 21, 23, 25, 26, 28, 29, 31, 33, 35, 37, 38, 40, 43, 45, 47, 49};

constexpr std::string_view ALPHANUMERIC = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ $%*+-./:";

enum Mode { Numeric, Alphanumeric, Byte };

struct ModeInfo {
    uint32_t indicator;
    int count_bits[3];
};

constexpr ModeInfo MODES[] = {
    {1, {10, 12, 14}},
    {2, {9, 11, 13}},
    {4, {8, 16, 16}},
};

struct Segment {
    Mode mode;
    size_t start;
    size_t len;
};

int size_class(int version) {
    return version < 10 ? 0 : version < 27 ? 1 : 2;
}

int raw_modules(int version) {
    int result = (16 * version + 128) * version + 64;
    if (version >= 2) {
        int align = version / 7 + 2;
        result -= (25 * align - 10) * align - 55;
        if (version >= 7) {
            result -= 36;
        }
    }
    return result;
}

int data_codewords(int version) {
    return raw_modules(version) / 8 - EC_PER_BLOCK[version] * BLOCKS[version];
}

bool fits(Mode mode, char c) {
    switch (mode) {
    case Numeric:
        return c >= '0' && c <= '9';
    case Alphanumeric:
        return ALPHANUMERIC.find(c) != std::string_view::npos;
    default:
        return true;
    }
}

size_t segment_bits(const Segment& s, int cls) {
    size_t header = 4 + static_cast<size_t>(MODES[s.mode].count_bits[cls]);
    switch (s.mode) {
    case Numeric:
        return header + (s.len * 10 + 2) / 3;
    case Alphanumeric:
        return header + (s.len * 11 + 1) / 2;
    default:
        return header + s.len * 8;
    }
}

std::vector<Segment> best_segments(std::string_view text, int cls) {
    size_t n = text.size();
    std::vector<size_t> cost(n + 1, SIZE_MAX);
    std::vector<Segment> last(n + 1);
    cost[0] = 0;
    for (size_t start = 0; start < n; ++start) {
        for (Mode mode : {Numeric, Alphanumeric, Byte}) {
            for (size_t end = start; end < n && fits(mode, text[end]); ++end) {
                Segment seg{mode, start, end - start + 1};
                size_t total = cost[start] + segment_bits(seg, cls);
                if (total < cost[end + 1]) {
                    cost[end + 1] = total;
                    last[end + 1] = seg;
                }
            }
        }
    }
    std::vector<Segment> out;
    for (size_t at = n; at > 0; at = last[at].start) {
        out.insert(out.begin(), last[at]);
    }
    return out;
}

class BitWriter {
public:
    void put(uint32_t value, int bits) {
        for (int i = bits - 1; i >= 0; --i) {
            if (count_ % 8 == 0) {
                bytes.push_back(0);
            }
            bytes.back() |= static_cast<uint8_t>(((value >> i) & 1) << (7 - count_ % 8));
            ++count_;
        }
    }

    size_t count() const { return count_; }

    std::vector<uint8_t> bytes;

private:
    size_t count_ = 0;
};

void write_segment(BitWriter& out, std::string_view text, const Segment& seg, int cls) {
    out.put(MODES[seg.mode].indicator, 4);
    out.put(static_cast<uint32_t>(seg.len), MODES[seg.mode].count_bits[cls]);
    std::string_view part = text.substr(seg.start, seg.len);
    size_t step = seg.mode == Numeric ? 3 : seg.mode == Alphanumeric ? 2 : 1;
    for (size_t i = 0; i < part.size(); i += step) {
        std::string_view group = part.substr(i, step);
        uint32_t value = 0;
        for (char c : group) {
            if (seg.mode == Numeric) {
                value = value * 10 + static_cast<uint32_t>(c - '0');
            } else if (seg.mode == Alphanumeric) {
                value = value * 45 + static_cast<uint32_t>(ALPHANUMERIC.find(c));
            } else {
                value = static_cast<uint8_t>(c);
            }
        }
        int size = static_cast<int>(group.size());
        out.put(value, seg.mode == Numeric ? size * 3 + 1 : seg.mode == Alphanumeric ? size * 5 + 1 : 8);
    }
}

uint8_t gf_mul(uint8_t a, uint8_t b) {
    int z = 0;
    for (int i = 7; i >= 0; --i) {
        z = (z << 1) ^ ((z >> 7) * 0x11d);
        z ^= ((b >> i) & 1) * a;
    }
    return static_cast<uint8_t>(z);
}

std::vector<uint8_t> rs_generator(int degree) {
    std::vector<uint8_t> poly(static_cast<size_t>(degree));
    poly.back() = 1;
    uint8_t root = 1;
    for (int i = 0; i < degree; ++i) {
        for (size_t j = 0; j < poly.size(); ++j) {
            poly[j] = gf_mul(poly[j], root);
            if (j + 1 < poly.size()) {
                poly[j] ^= poly[j + 1];
            }
        }
        root = gf_mul(root, 2);
    }
    return poly;
}

std::vector<uint8_t> rs_remainder(std::span<const uint8_t> data, const std::vector<uint8_t>& gen) {
    std::vector<uint8_t> rem(gen.size());
    for (uint8_t b : data) {
        uint8_t factor = b ^ rem.front();
        rem.erase(rem.begin());
        rem.push_back(0);
        for (size_t i = 0; i < rem.size(); ++i) {
            rem[i] ^= gf_mul(gen[i], factor);
        }
    }
    return rem;
}

std::vector<uint8_t> add_error_correction(const std::vector<uint8_t>& data, int version) {
    size_t blocks = BLOCKS[version];
    size_t ec_len = EC_PER_BLOCK[version];
    size_t total = static_cast<size_t>(raw_modules(version)) / 8;
    size_t short_blocks = blocks - total % blocks;
    size_t short_data = total / blocks - ec_len;
    auto gen = rs_generator(static_cast<int>(ec_len));

    std::vector<std::span<const uint8_t>> parts;
    std::vector<std::vector<uint8_t>> ecs;
    size_t at = 0;
    for (size_t i = 0; i < blocks; ++i) {
        size_t len = short_data + (i >= short_blocks ? 1 : 0);
        parts.push_back(std::span(data).subspan(at, len));
        ecs.push_back(rs_remainder(parts.back(), gen));
        at += len;
    }
    std::vector<uint8_t> out;
    for (size_t i = 0; i <= short_data; ++i) {
        for (const auto& part : parts) {
            if (i < part.size()) {
                out.push_back(part[i]);
            }
        }
    }
    for (size_t i = 0; i < ec_len; ++i) {
        for (const auto& ec : ecs) {
            out.push_back(ec[i]);
        }
    }
    return out;
}

class Matrix {
public:
    explicit Matrix(int version) : version_(version), size_(version * 4 + 17), dark_(cells()), fixed_(cells()) {
        for (int i = 0; i < size_; ++i) {
            set_fixed(6, i, i % 2 == 0);
            set_fixed(i, 6, i % 2 == 0);
        }
        draw_finder(3, 3);
        draw_finder(3, size_ - 4);
        draw_finder(size_ - 4, 3);
        draw_alignment();
        draw_format(0);
        draw_version();
    }

    void draw_codewords(const std::vector<uint8_t>& data) {
        size_t bit = 0;
        for (int right = size_ - 1; right >= 1; right -= 2) {
            if (right == 6) {
                right = 5;
            }
            bool upward = ((right + 1) & 2) == 0;
            for (int vert = 0; vert < size_; ++vert) {
                int row = upward ? size_ - 1 - vert : vert;
                for (int col : {right, right - 1}) {
                    if (!fixed_[at(row, col)] && bit < data.size() * 8) {
                        dark_[at(row, col)] = (data[bit / 8] >> (7 - bit % 8)) & 1;
                        ++bit;
                    }
                }
            }
        }
    }

    void apply_best_mask() {
        int best = 0;
        int best_penalty = INT_MAX;
        for (int mask = 0; mask < 8; ++mask) {
            toggle_mask(mask);
            draw_format(mask);
            int p = penalty();
            if (p < best_penalty) {
                best = mask;
                best_penalty = p;
            }
            toggle_mask(mask);
        }
        toggle_mask(best);
        draw_format(best);
    }

    Code finish() && { return {size_, std::move(dark_)}; }

private:
    size_t cells() const { return static_cast<size_t>(size_ * size_); }
    size_t at(int row, int col) const { return static_cast<size_t>(row * size_ + col); }

    void set_fixed(int row, int col, bool dark) {
        dark_[at(row, col)] = dark;
        fixed_[at(row, col)] = 1;
    }

    void draw_finder(int row, int col) {
        for (int dy = -4; dy <= 4; ++dy) {
            for (int dx = -4; dx <= 4; ++dx) {
                int r = row + dy;
                int c = col + dx;
                if (r >= 0 && r < size_ && c >= 0 && c < size_) {
                    int dist = std::max(std::abs(dx), std::abs(dy));
                    set_fixed(r, c, dist != 2 && dist != 4);
                }
            }
        }
    }

    void draw_alignment() {
        if (version_ < 2) {
            return;
        }
        int count = version_ / 7 + 2;
        int step = (version_ * 8 + count * 3 + 5) / (count * 4 - 4) * 2;
        std::vector<int> centers{6};
        for (int i = count - 2; i >= 0; --i) {
            centers.push_back(size_ - 7 - i * step);
        }
        for (int i = 0; i < count; ++i) {
            for (int j = 0; j < count; ++j) {
                bool corner = (i == 0 && j == 0) || (i == 0 && j == count - 1) || (i == count - 1 && j == 0);
                if (corner) {
                    continue;
                }
                for (int dy = -2; dy <= 2; ++dy) {
                    for (int dx = -2; dx <= 2; ++dx) {
                        set_fixed(centers[static_cast<size_t>(i)] + dy, centers[static_cast<size_t>(j)] + dx, std::max(std::abs(dx), std::abs(dy)) != 1);
                    }
                }
            }
        }
    }

    void draw_format(int mask) {
        int rem = mask;
        for (int i = 0; i < 10; ++i) {
            rem = (rem << 1) ^ ((rem >> 9) * 0x537);
        }
        int bits = (mask << 10 | rem) ^ 0x5412;
        auto bit = [&](int i) { return ((bits >> i) & 1) != 0; };
        for (int i = 0; i <= 5; ++i) {
            set_fixed(i, 8, bit(i));
        }
        set_fixed(7, 8, bit(6));
        set_fixed(8, 8, bit(7));
        set_fixed(8, 7, bit(8));
        for (int i = 9; i < 15; ++i) {
            set_fixed(8, 14 - i, bit(i));
        }
        for (int i = 0; i < 8; ++i) {
            set_fixed(8, size_ - 1 - i, bit(i));
        }
        for (int i = 8; i < 15; ++i) {
            set_fixed(size_ - 15 + i, 8, bit(i));
        }
        set_fixed(size_ - 8, 8, true);
    }

    void draw_version() {
        if (version_ < 7) {
            return;
        }
        int rem = version_;
        for (int i = 0; i < 12; ++i) {
            rem = (rem << 1) ^ ((rem >> 11) * 0x1f25);
        }
        int bits = version_ << 12 | rem;
        for (int i = 0; i < 18; ++i) {
            bool dark = ((bits >> i) & 1) != 0;
            int a = size_ - 11 + i % 3;
            set_fixed(i / 3, a, dark);
            set_fixed(a, i / 3, dark);
        }
    }

    static bool masked(int mask, int r, int c) {
        switch (mask) {
        case 0: return (r + c) % 2 == 0;
        case 1: return r % 2 == 0;
        case 2: return c % 3 == 0;
        case 3: return (r + c) % 3 == 0;
        case 4: return (r / 2 + c / 3) % 2 == 0;
        case 5: return r * c % 2 + r * c % 3 == 0;
        case 6: return (r * c % 2 + r * c % 3) % 2 == 0;
        default: return ((r + c) % 2 + r * c % 3) % 2 == 0;
        }
    }

    void toggle_mask(int mask) {
        for (int r = 0; r < size_; ++r) {
            for (int c = 0; c < size_; ++c) {
                if (!fixed_[at(r, c)] && masked(mask, r, c)) {
                    dark_[at(r, c)] ^= 1;
                }
            }
        }
    }

    int line_penalty(int line, bool rows) const {
        constexpr int FINDER = 0b10111010000;
        constexpr int FINDER_REVERSED = 0b00001011101;
        int result = 0;
        int run = 0;
        int window = 0;
        uint8_t previous = 2;
        for (int i = 0; i < size_; ++i) {
            uint8_t cell = rows ? dark_[at(line, i)] : dark_[at(i, line)];
            run = cell == previous ? run + 1 : 1;
            previous = cell;
            if (run == 5) {
                result += 3;
            } else if (run > 5) {
                ++result;
            }
            window = (window << 1 | cell) & 0x7ff;
            if (i >= 10 && (window == FINDER || window == FINDER_REVERSED)) {
                result += 40;
            }
        }
        return result;
    }

    int penalty() const {
        int result = 0;
        int dark = 0;
        for (int r = 0; r < size_; ++r) {
            result += line_penalty(r, true) + line_penalty(r, false);
            for (int c = 0; c < size_; ++c) {
                uint8_t cell = dark_[at(r, c)];
                dark += cell;
                if (r + 1 < size_ && c + 1 < size_ && cell == dark_[at(r, c + 1)] && cell == dark_[at(r + 1, c)] && cell == dark_[at(r + 1, c + 1)]) {
                    result += 3;
                }
            }
        }
        int total = size_ * size_;
        return result + std::abs(dark * 20 - total * 10) / total * 10;
    }

    int version_;
    int size_;
    std::vector<uint8_t> dark_;
    std::vector<uint8_t> fixed_;
};

}

std::optional<Code> encode(std::string_view text) {
    for (int version = 1; version <= MAX_VERSION; ++version) {
        int cls = size_class(version);
        auto segments = best_segments(text, cls);
        size_t capacity = static_cast<size_t>(data_codewords(version)) * 8;
        size_t needed = 0;
        for (const Segment& seg : segments) {
            needed += segment_bits(seg, cls);
        }
        if (needed > capacity) {
            continue;
        }
        BitWriter bits;
        for (const Segment& seg : segments) {
            write_segment(bits, text, seg, cls);
        }
        bits.put(0, static_cast<int>(std::min<size_t>(4, capacity - bits.count())));
        bits.put(0, static_cast<int>((8 - bits.count() % 8) % 8));
        for (uint8_t pad = 0xec; bits.count() < capacity; pad ^= 0xec ^ 0x11) {
            bits.put(pad, 8);
        }
        Matrix matrix(version);
        matrix.draw_codewords(add_error_correction(bits.bytes, version));
        matrix.apply_best_mask();
        return std::move(matrix).finish();
    }
    return std::nullopt;
}

}