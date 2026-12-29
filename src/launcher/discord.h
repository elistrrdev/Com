#pragma once

#include "launcher/json.h"

class DiscordRpc {
public:
    explicit DiscordRpc(uint8_t mode);
    DiscordRpc(const DiscordRpc&) = delete;
    DiscordRpc& operator=(const DiscordRpc&) = delete;
    ~DiscordRpc();

    void set_mode(uint8_t mode);
    void update(const std::string& details, const std::string& state);

private:
    bool connect();
    void disconnect();
    bool send_frame(uint32_t opcode, const std::string& payload);
    void clear();
    bool set_activity(json::Value activity);

    HANDLE pipe_ = INVALID_HANDLE_VALUE;
    uint64_t start_ts_ = 0;
    uint8_t mode_ = 0;
    std::string last_state_;
};