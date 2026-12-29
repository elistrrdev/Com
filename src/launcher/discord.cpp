#include "launcher/discord.h"

#include "shared/version.h"

namespace {

constexpr uint8_t MODE_ON = 0;
constexpr uint8_t MODE_HIDDEN = 1;

uint64_t unix_seconds() {
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    uint64_t ticks = (static_cast<uint64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
    return ticks / 10000000ull - 11644473600ull;
}

}

DiscordRpc::DiscordRpc(uint8_t mode) : start_ts_(unix_seconds()), mode_(mode) {}

DiscordRpc::~DiscordRpc() {
    clear();
    disconnect();
}

void DiscordRpc::set_mode(uint8_t mode) {
    mode_ = mode;
    last_state_.clear();
    if (mode != MODE_ON && mode != MODE_HIDDEN) {
        clear();
        disconnect();
    }
}

void DiscordRpc::disconnect() {
    if (pipe_ != INVALID_HANDLE_VALUE) {
        CloseHandle(pipe_);
        pipe_ = INVALID_HANDLE_VALUE;
    }
}

bool DiscordRpc::connect() {
    if (pipe_ != INVALID_HANDLE_VALUE) {
        return true;
    }
    for (int i = 0; i < 10; ++i) {
        std::wstring path = L"\\\\.\\pipe\\discord-ipc-" + std::to_wstring(i);
        pipe_ = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (pipe_ == INVALID_HANDLE_VALUE) {
            continue;
        }
        if (send_frame(0, json::dump(json::Value::object({{"v", 1}, {"client_id", version::DISCORD_CLIENT_ID}})))) {
            return true;
        }
        disconnect();
    }
    return false;
}

bool DiscordRpc::send_frame(uint32_t opcode, const std::string& payload) {
    uint32_t header[2] = {opcode, static_cast<uint32_t>(payload.size())};
    std::string buf(reinterpret_cast<const char*>(header), sizeof(header));
    buf += payload;
    size_t done = 0;
    while (done < buf.size()) {
        DWORD put = 0;
        if (!WriteFile(pipe_, buf.data() + done, static_cast<DWORD>(buf.size() - done), &put, nullptr) || put == 0) {
            return false;
        }
        done += put;
    }
    return true;
}

bool DiscordRpc::set_activity(json::Value activity) {
    uint32_t pid = GetCurrentProcessId();
    json::Value args = json::Value::object({{"pid", pid}});
    if (activity.is_object()) {
        args.set("activity", std::move(activity));
    }
    return send_frame(1, json::dump(json::Value::object({
        {"cmd", "SET_ACTIVITY"},
        {"args", std::move(args)},
        {"nonce", std::to_string(pid)},
    })));
}

void DiscordRpc::update(const std::string& details, const std::string& state) {
    if (mode_ != MODE_ON && mode_ != MODE_HIDDEN) {
        return;
    }
    bool hidden = mode_ == MODE_HIDDEN;
    std::string sig = hidden ? "Com Client" : details + "|" + state;
    if (sig == last_state_ || !connect()) {
        return;
    }
    json::Value activity = json::Value::object({
        {"details", hidden ? sig : details},
        {"assets", json::Value::object({
            {"large_image", "https://raw.githubusercontent.com/elistrrdev/Com/main/assets/logo-bg.png"},
            {"large_text", hidden ? sig : std::string("Com ") + version::APP_VERSION},
        })},
    });
    if (!hidden) {
        activity.set("state", state);
        activity.set("timestamps", json::Value::object({{"start", start_ts_}}));
    }
    if (set_activity(std::move(activity))) {
        last_state_ = sig;
    } else {
        disconnect();
    }
}

void DiscordRpc::clear() {
    if (pipe_ != INVALID_HANDLE_VALUE) {
        set_activity({});
    }
    last_state_.clear();
}