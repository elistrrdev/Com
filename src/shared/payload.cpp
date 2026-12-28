#include "shared/payload.h"

#include "shared/inflate.h"

namespace payload {

namespace {

constexpr size_t MAX_PAYLOAD_SIZE = 128 * 1024 * 1024;

std::optional<size_t> packed_size(std::span<const uint8_t> data) {
    if (data.size() < 8 || memcmp(data.data(), "CMD1", 4) != 0) {
        return std::nullopt;
    }
    uint32_t raw;
    memcpy(&raw, &data[4], 4);
    return raw;
}

}

size_t unpacked_size(std::span<const uint8_t> data) {
    auto raw = packed_size(data);
    return raw && *raw > 0 && *raw <= MAX_PAYLOAD_SIZE ? *raw : data.size();
}

std::optional<Bytes> unpack(std::span<const uint8_t> data) {
    if (data.empty()) {
        return std::nullopt;
    }
    auto raw = packed_size(data);
    if (!raw) {
        return Bytes(data.begin(), data.end());
    }
    if (*raw == 0 || *raw > MAX_PAYLOAD_SIZE) {
        return std::nullopt;
    }
    Bytes out;
    out.reserve(*raw);
    if (!inflate_raw(data.subspan(8), out, *raw) || out.size() != *raw) {
        return std::nullopt;
    }
    return out;
}

}