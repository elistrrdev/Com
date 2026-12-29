#pragma once

#include "launcher/account.h"
#include "launcher/config.h"
#include "launcher/hero_state.h"
#include "launcher/hit.h"
#include "launcher/sysinfo.h"
#include "shared/text.h"

enum class Tab {
    Home,
    Servers,
    Settings,
};

enum class SettingsSub {
    Game,
    Launcher,
    Reset,
    About,
};

enum class Menu {
    None,
    Accounts,
    LaunchVersion,
    ServersVersion,
    Presets,
};

enum class TextField {
    None,
    ServerName,
    ServerAddr,
    RamMb,
    ResW,
    ResH,
    JvmArgs,
    PreLaunch,
    Wrapper,
    PostExit,
};

struct ToastState {
    std::string title;
    std::string subtitle;
    bool error = false;
    uint32_t ticks_left = 0;
};

struct ResetConfirm {
    Hit::Kind action = Hit::None;
    uint8_t ticks_left = 0;
};

struct RemoveConfirm {
    size_t index = 0;
    uint8_t ticks_left = 0;
};

struct ServerEditor {
    std::optional<size_t> index;
    std::string name;
    std::string address;
};

struct ResPreset {
    uint32_t width;
    uint32_t height;
    const char* label;
};

inline constexpr ResPreset RES_PRESETS[] = {
    {854, 480, "854 x 480"},
    {1280, 720, "1280 x 720"},
    {1600, 900, "1600 x 900"},
    {1920, 1080, "1920 x 1080"},
    {2560, 1440, "2560 x 1440"},
};

inline constexpr const char* VERSIONS[] = {"1.8.9", "1.7.10"};

struct UiState {
    Tab active_tab = Tab::Home;
    SettingsSub settings_sub = SettingsSub::Game;
    Menu menu = Menu::None;
    Hit hover;
    Settings settings;
    std::vector<ServerEntry> servers;
    AccountsStore accounts;
    SysInfo sysinfo;
    std::string status_text;
    float progress = 0.0f;
    std::string report_file;
    HeroState hero_state = HeroState::Idle;
    bool hero_pressed = false;
    std::optional<ServerEditor> server_editor;
    TextField focused_field = TextField::None;
    std::optional<RemoveConfirm> remove_account_confirm;
    std::optional<RemoveConfirm> remove_server_confirm;
    std::optional<ResetConfirm> reset_confirm;
    std::map<std::string, Bytes> avatars;
    bool ms_modal_open = false;
    bool ms_loading = false;
    std::string ms_code;
    std::string ms_uri = "https://www.microsoft.com/link";
    uint32_t ms_expires_left = 0;
    std::string ms_error;
    float scroll_settings = 0.0f;
    float scroll_servers = 0.0f;
    bool ram_dragging = false;
    bool own_corners = false;
    std::optional<ToastState> toast;

    void push_toast(std::string title, std::string subtitle);
    void push_error(std::string title, std::string subtitle);
    uint32_t max_ram_mb() const;
    float max_scroll_settings() const;
    float max_scroll_servers() const;
    size_t quick_count() const;
    bool adding_server() const { return server_editor && !server_editor->index; }
    size_t server_row(size_t index) const { return index + (adding_server() ? 1 : 0); }
    bool removing_account(size_t index) const { return remove_account_confirm && remove_account_confirm->index == index; }
    bool removing_server(size_t index) const { return remove_server_confirm && remove_server_confirm->index == index; }
    bool reset_armed(Hit::Kind action) const { return reset_confirm && reset_confirm->action == action; }
    bool hero_busy() const { return hero_state == HeroState::Launching || hero_state == HeroState::Running; }
    bool hero_failed() const { return hero_state == HeroState::Error || hero_state == HeroState::Crashed; }
};