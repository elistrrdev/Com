#include "shared/inflate.h"

namespace {

constexpr int FAST_BITS = 10;
constexpr int MAX_BITS = 15;

constexpr uint16_t LEN_BASE[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
constexpr uint8_t LEN_EXTRA[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
constexpr uint16_t DIST_BASE[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
constexpr uint8_t DIST_EXTRA[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
constexpr uint8_t CODE_ORDER[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};

struct Huffman {
    uint16_t fast[1 << FAST_BITS];
    uint16_t count[MAX_BITS + 1];
    uint16_t symbol[288];

    bool build(const uint8_t* lengths, int n) {
        memset(fast, 0, sizeof(fast));
        memset(count, 0, sizeof(count));
        for (int i = 0; i < n; ++i) {
            ++count[lengths[i]];
        }
        count[0] = 0;
        int left = 1;
        for (int len = 1; len <= MAX_BITS; ++len) {
            left = left * 2 - count[len];
            if (left < 0) {
                return false;
            }
        }
        uint16_t offset[MAX_BITS + 2] = {};
        uint32_t next[MAX_BITS + 2] = {};
        for (int len = 1; len <= MAX_BITS; ++len) {
            offset[len + 1] = static_cast<uint16_t>(offset[len] + count[len]);
            next[len + 1] = (next[len] + count[len]) << 1;
        }
        for (int sym = 0; sym < n; ++sym) {
            int len = lengths[sym];
            if (len == 0) {
                continue;
            }
            symbol[offset[len]++] = static_cast<uint16_t>(sym);
            uint32_t code = next[len]++;
            if (len > FAST_BITS) {
                continue;
            }
            uint32_t rev = 0;
            for (int b = 0; b < len; ++b) {
                rev |= ((code >> b) & 1) << (len - 1 - b);
            }
            for (uint32_t slot = rev; slot < (1u << FAST_BITS); slot += 1u << len) {
                fast[slot] = static_cast<uint16_t>((sym << 4) | len);
            }
        }
        return true;
    }
};

struct BitReader {
    const uint8_t* p;
    const uint8_t* end;
    uint64_t bits = 0;
    int avail = 0;
    int padding = 0;

    void refill() {
        while (avail <= 56) {
            if (p < end) {
                bits |= static_cast<uint64_t>(*p++) << avail;
            } else {
                padding += 8;
            }
            avail += 8;
        }
    }

    bool overrun() const { return padding > avail; }

    uint32_t take(int n) {
        uint32_t v = static_cast<uint32_t>(bits & ((1ull << n) - 1));
        bits >>= n;
        avail -= n;
        return v;
    }

    int decode(const Huffman& h) {
        uint16_t hit = h.fast[bits & ((1u << FAST_BITS) - 1)];
        if (hit) {
            take(hit & 15);
            return hit >> 4;
        }
        int code = 0;
        int first = 0;
        int index = 0;
        for (int len = 1; len <= MAX_BITS; ++len) {
            code |= static_cast<int>((bits >> (len - 1)) & 1);
            int count = h.count[len];
            if (code - count < first) {
                take(len);
                return h.symbol[index + (code - first)];
            }
            index += count;
            first = (first + count) << 1;
            code <<= 1;
        }
        return -1;
    }
};

bool read_dynamic(BitReader& r, Huffman& lit, Huffman& dist) {
    r.refill();
    int nlit = static_cast<int>(r.take(5)) + 257;
    int ndist = static_cast<int>(r.take(5)) + 1;
    int ncode = static_cast<int>(r.take(4)) + 4;
    if (nlit > 286 || ndist > 30) {
        return false;
    }
    uint8_t lengths[320] = {};
    for (int i = 0; i < ncode; ++i) {
        r.refill();
        lengths[CODE_ORDER[i]] = static_cast<uint8_t>(r.take(3));
    }
    Huffman codes;
    if (!codes.build(lengths, 19)) {
        return false;
    }
    memset(lengths, 0, sizeof(lengths));
    int i = 0;
    while (i < nlit + ndist) {
        r.refill();
        int sym = r.decode(codes);
        if (sym < 0 || r.overrun()) {
            return false;
        }
        if (sym < 16) {
            lengths[i++] = static_cast<uint8_t>(sym);
            continue;
        }
        uint8_t value = 0;
        int repeat;
        if (sym == 16) {
            if (i == 0) {
                return false;
            }
            value = lengths[i - 1];
            repeat = 3 + static_cast<int>(r.take(2));
        } else if (sym == 17) {
            repeat = 3 + static_cast<int>(r.take(3));
        } else {
            repeat = 11 + static_cast<int>(r.take(7));
        }
        if (i + repeat > nlit + ndist) {
            return false;
        }
        while (repeat-- > 0) {
            lengths[i++] = value;
        }
    }
    return lit.build(lengths, nlit) && dist.build(lengths + nlit, ndist);
}

bool build_fixed(Huffman& lit, Huffman& dist) {
    uint8_t lengths[288];
    for (int i = 0; i < 288; ++i) {
        lengths[i] = static_cast<uint8_t>(i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8);
    }
    uint8_t dist_lengths[30];
    memset(dist_lengths, 5, sizeof(dist_lengths));
    return lit.build(lengths, 288) && dist.build(dist_lengths, 30);
}

bool inflate_codes(BitReader& r, const Huffman& lit, const Huffman& dist, Bytes& out, size_t limit) {
    while (true) {
        r.refill();
        int sym = r.decode(lit);
        if (sym < 0 || r.overrun()) {
            return false;
        }
        if (sym < 256) {
            if (out.size() >= limit) {
                return false;
            }
            out.push_back(static_cast<uint8_t>(sym));
            continue;
        }
        if (sym == 256) {
            return true;
        }
        sym -= 257;
        if (sym >= 29) {
            return false;
        }
        size_t len = LEN_BASE[sym] + r.take(LEN_EXTRA[sym]);
        int dsym = r.decode(dist);
        if (dsym < 0 || dsym >= 30) {
            return false;
        }
        size_t back = DIST_BASE[dsym] + r.take(DIST_EXTRA[dsym]);
        if (r.overrun() || back > out.size() || len > limit - out.size()) {
            return false;
        }
        size_t at = out.size();
        out.resize(at + len);
        uint8_t* dst = out.data() + at;
        const uint8_t* src = dst - back;
        for (size_t i = 0; i < len; ++i) {
            dst[i] = src[i];
        }
    }
}

bool inflate_stored(BitReader& r, Bytes& out, size_t limit) {
    r.take(r.avail & 7);
    r.refill();
    uint32_t len = r.take(16);
    uint32_t inverse = r.take(16);
    if (r.overrun() || (len ^ inverse) != 0xffff || len > limit - out.size()) {
        return false;
    }
    while (len > 0 && r.avail > r.padding) {
        out.push_back(static_cast<uint8_t>(r.take(8)));
        --len;
    }
    if (len > static_cast<size_t>(r.end - r.p)) {
        return false;
    }
    if (len > 0) {
        out.insert(out.end(), r.p, r.p + len);
        r.p += len;
        r.bits = 0;
        r.avail = 0;
        r.padding = 0;
    }
    return true;
}

}

bool inflate_raw(std::span<const uint8_t> in, Bytes& out, size_t limit) {
    BitReader r{in.data(), in.data() + in.size()};
    auto tables = std::make_unique<std::array<Huffman, 2>>();
    Huffman& lit = (*tables)[0];
    Huffman& dist = (*tables)[1];
    bool last = false;
    while (!last) {
        r.refill();
        last = r.take(1) != 0;
        uint32_t type = r.take(2);
        if (r.overrun()) {
            return false;
        }
        bool ok = false;
        if (type == 0) {
            ok = inflate_stored(r, out, limit);
        } else if (type == 1) {
            ok = build_fixed(lit, dist) && inflate_codes(r, lit, dist, out, limit);
        } else if (type == 2) {
            ok = read_dynamic(r, lit, dist) && inflate_codes(r, lit, dist, out, limit);
        }
        if (!ok) {
            return false;
        }
    }
    return true;
}