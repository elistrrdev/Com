#pragma once

#include "launcher/config.h"
#include "launcher/events.h"

namespace servers {

struct HostPort {
    std::string host;
    uint16_t port = 25565;
};

HostPort split_host_port(std::string_view addr);
void spawn_ping_all(const std::vector<ServerEntry>& list, const std::string& version_id, const EventChannel& tx);
DWORD write_servers_dat(const std::vector<ServerEntry>& list, const std::string& game_dir);

}