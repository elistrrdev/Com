#pragma once

#include "launcher/config.h"
#include "shared/result.h"

namespace servers_dat {

Result<size_t> add_missing(const std::vector<ServerEntry>& list, const std::string& game_dir);

}