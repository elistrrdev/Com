#pragma once

#include "shared/text.h"

bool inflate_raw(std::span<const uint8_t> in, Bytes& out, size_t limit = SIZE_MAX);