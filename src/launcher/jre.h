#pragma once

#include "shared/result.h"

using StatusFn = std::function<void(const std::string&)>;

Result<std::string> ensure_jre8(const StatusFn& status);