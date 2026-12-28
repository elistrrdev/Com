#pragma once

#include "launcher/events.h"

namespace updater {

bool is_installed_copy();
void spawn_check(EventChannel tx);

}