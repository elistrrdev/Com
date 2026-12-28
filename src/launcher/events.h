#pragma once

#include "launcher/account.h"
#include "launcher/hero_state.h"
#include "shared/text.h"

namespace events {

struct Status {
    std::string text;
};

struct Toast {
    std::string title;
    std::string subtitle;
};

struct MsDeviceCode {
    std::string user_code;
    std::string verification_uri;
    uint32_t expires_in = 0;
};

struct MsSignedIn {
    Account account;
};

struct MsTokenRefreshed {
    Account account;
};

struct MsAuthError {
    std::string message;
};

struct AvatarReady {
    std::string uuid;
    Bytes bgra;
};

struct ServerPing {
    size_t index = 0;
    std::optional<uint32_t> online;
};

struct GameState {
    HeroState state = HeroState::Idle;
    std::string message;
};

struct UpdateStarting {};

}

using AppEvent = std::variant<
    events::Status,
    events::Toast,
    events::MsDeviceCode,
    events::MsSignedIn,
    events::MsTokenRefreshed,
    events::MsAuthError,
    events::AvatarReady,
    events::ServerPing,
    events::GameState,
    events::UpdateStarting>;

class EventChannel {
public:
    EventChannel() : queue_(std::make_shared<Queue>()) {}

    void send(AppEvent ev) const {
        std::lock_guard lock(queue_->mutex);
        queue_->items.push_back(std::move(ev));
    }

    std::optional<AppEvent> try_recv() const {
        std::lock_guard lock(queue_->mutex);
        if (queue_->items.empty()) {
            return std::nullopt;
        }
        AppEvent ev = std::move(queue_->items.front());
        queue_->items.pop_front();
        return ev;
    }

private:
    struct Queue {
        std::mutex mutex;
        std::deque<AppEvent> items;
    };

    std::shared_ptr<Queue> queue_;
};