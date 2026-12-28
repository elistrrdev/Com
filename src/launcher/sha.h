#pragma once

#include "shared/text.h"

std::string sha1_hex(const Bytes& data);
std::string sha256_hex(const Bytes& data);