#pragma once

#include "launcher/config.h"
#include "launcher/events.h"

namespace servers {

struct HostPort {
    std::string host;
    uint16_t port = 25565;
};

HostPort resolve(std::string_view addr);
void spawn_ping_all(const std::vector<ServerEntry>& list, const std::string& version_id, const EventChannel& tx);

}