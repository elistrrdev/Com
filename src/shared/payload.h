#pragma once

#include "shared/text.h"

namespace payload {

size_t unpacked_size(std::span<const uint8_t> data);
std::optional<Bytes> unpack(std::span<const uint8_t> data);

}