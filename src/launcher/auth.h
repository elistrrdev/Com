#pragma once

#include "launcher/events.h"
#include "shared/result.h"

namespace auth {

void spawn_avatar_fetch(std::string uuid, EventChannel tx);
void spawn_device_code_login(EventChannel tx);
Result<Account> refresh_account(const Account& account);

}