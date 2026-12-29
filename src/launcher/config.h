#pragma once

struct Settings {
    std::string selected_version = "1.8.9";
    bool show_advanced = false;
    uint32_t ram_mb = 4096;
    bool preallocate = false;
    uint32_t res_width = 854;
    uint32_t res_height = 480;
    bool fullscreen = false;
    bool intel_perf_flag = true;
    std::string jvm_args;
    uint8_t on_game_error = 0;
    uint8_t on_game_crash = 0;
    std::string pre_launch_cmd;
    std::string wrapper_cmd;
    std::string post_exit_cmd;
    uint8_t on_game_launch = 1;
    uint8_t on_game_close = 1;
    uint8_t discord_rpc = 0;
    bool animations = true;
    uint8_t on_system_startup = 2;
    uint8_t deep_link_behavior = 0;
    uint8_t deep_link_version = 0;
    std::string game_dir;
    std::string downloads_dir;
    std::string jre_dir;

    Settings();
    static Settings load();
    void save() const;
    std::string active_game_dir() const;
    std::string active_assets_dir() const;
    std::string active_java_dir() const;
    void reset_game();
    void reset_launcher();
};

enum class PingState {
    Checking,
    Online,
    Offline,
};

struct ServerEntry {
    std::string name;
    std::string address;
    std::string icon;
    std::optional<uint32_t> online;
    PingState ping = PingState::Checking;
};

std::vector<ServerEntry> load_old_servers();
void remove_old_servers();