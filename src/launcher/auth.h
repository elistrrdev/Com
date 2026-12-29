#pragma once

#include "launcher/events.h"
#include "shared/result.h"

namespace auth {

void spawn_avatar_fetch(std::string uuid, EventChannel tx);
using LoginCounter = std::shared_ptr<std::atomic<uint32_t>>;

void spawn_device_code_login(LoginCounter current, EventChannel tx);
Result<Account> refresh_account(const Account& account);

}