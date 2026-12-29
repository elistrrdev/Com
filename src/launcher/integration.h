#pragma once

#include "launcher/config.h"

namespace integration {

struct DeepLink {
    std::string version;
    std::string server;
};

struct StartArgs {
    bool system_startup = false;
    std::string link;
};

StartArgs parse_command_line();
std::optional<DeepLink> parse_link(std::string_view link);
void register_links();
void sync_startup(const Settings& settings);

}