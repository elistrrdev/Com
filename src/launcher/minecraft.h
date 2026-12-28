#pragma once

#include "launcher/config.h"
#include "launcher/events.h"

namespace minecraft {

struct LaunchRequest {
    std::string version_id;
    Settings settings;
    Account account;
    std::optional<std::string> server_addr;
};

void spawn_launch(LaunchRequest request, EventChannel tx);
void run_launch(LaunchRequest request, const EventChannel& tx);

}