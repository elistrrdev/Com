#include "launcher/discord.h"

#include "launcher/json.h"
#include "shared/version.h"

namespace {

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
    if (mode != 0) {
        clear();
        disconnect();
    } else {
        last_state_.clear();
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

void DiscordRpc::update(const std::string& details, const std::string& state) {
    if (mode_ != 0) {
        return;
    }
    std::string sig = details + "|" + state;
    if (sig == last_state_ || !connect()) {
        return;
    }
    uint32_t pid = GetCurrentProcessId();
    json::Value payload = json::Value::object({
        {"cmd", "SET_ACTIVITY"},
        {"args", json::Value::object({
            {"pid", pid},
            {"activity", json::Value::object({
                {"details", details},
                {"state", state},
                {"timestamps", json::Value::object({{"start", start_ts_}})},
                {"assets", json::Value::object({
                    {"large_image", "https://raw.githubusercontent.com/elistrrdev/Com/main/assets/logo-bg.png"},
                    {"large_text", std::string("Com ") + version::APP_VERSION},
                })},
            })},
        })},
        {"nonce", std::to_string(pid)},
    });
    if (send_frame(1, json::dump(payload))) {
        last_state_ = sig;
    } else {
        disconnect();
    }
}

void DiscordRpc::clear() {
    if (pipe_ != INVALID_HANDLE_VALUE) {
        uint32_t pid = GetCurrentProcessId();
        send_frame(1, json::dump(json::Value::object({
            {"cmd", "SET_ACTIVITY"},
            {"args", json::Value::object({{"pid", pid}})},
            {"nonce", "clear-" + std::to_string(pid)},
        })));
    }
    last_state_.clear();
}