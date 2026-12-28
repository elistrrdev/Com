#pragma once

#include "shared/result.h"
#include "shared/text.h"

namespace zip {

using Filter = std::function<std::optional<std::string>(const std::string&)>;

Result<size_t> extract(const Bytes& data, const std::string& dest, const Filter& filter);
Result<size_t> extract_strip_top(const Bytes& data, const std::string& dest);

}