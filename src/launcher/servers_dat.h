#pragma once

#include "launcher/config.h"
#include "shared/result.h"
#include "shared/text.h"

namespace servers_dat {

std::string path(const std::string& game_dir);
Result<std::vector<ServerEntry>> load(const std::string& game_dir);
Result<bool> add_missing(const std::string& game_dir, const std::vector<ServerEntry>& list);
Result<bool> edit(const std::string& game_dir, size_t index, const ServerEntry& before, const ServerEntry& after);
Result<bool> remove(const std::string& game_dir, size_t index, const ServerEntry& before);
std::optional<Bytes> decode_icon(const std::string& base64);

}