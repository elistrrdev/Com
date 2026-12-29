#pragma once

#include "launcher/discord.h"
#include "launcher/events.h"
#include "launcher/renderer.h"
#include "launcher/tray.h"
#include "launcher/ui_state.h"

struct MousePoint {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
};

class App {
public:
    App(HWND hwnd, uint32_t dpi, UiState state, Renderer renderer);

    UINT taskbar_created_msg() const { return tray_.taskbar_created_msg(); }
    void restore_tray() { tray_.restore(); }
    void show_tray_menu() const { tray_.show_menu(); }

    void paint();
    void resize(uint32_t w, uint32_t h);
    void set_dpi(uint32_t dpi, uint32_t w, uint32_t h);

    void tick();
    void drain_events();
    void open_link(const std::string& link);
    void tray_command(UINT cmd);

    void mouse_move(LPARAM lp);
    void mouse_leave();
    void mouse_down(LPARAM lp);
    void mouse_up();
    void mouse_wheel(float notches);
    bool key_down(WPARAM key);
    void type_char(wchar_t ch);

private:
    void redraw() const;
    MousePoint mouse_point(LPARAM lp) const;

    void click(Hit hit, const MousePoint& at);
    void click_accounts(Hit hit);
    void click_servers(Hit hit);
    void click_settings(Hit hit, const MousePoint& at);
    void click_reset(Hit hit);
    void click_about(Hit hit);
    void click_folder(Hit hit);

    bool handle_event(AppEvent& ev);
    bool on_game_state(const events::GameState& ev);
    void on_signed_in(const Account& account);

    void set_tab(Tab tab);
    void set_settings_sub(SettingsSub sub);
    void toggle_menu(Menu before, Menu menu);
    void set_version(const std::string& version);
    void leave_field();
    void update_hover();
    void check_servers_file();
    bool check_accounts_file();
    void save_accounts();
    void start_login();
    void cancel_login();
    void close_modal();
    void start_launch(std::optional<std::string> server_addr);
    void reload_servers(bool ping_all = false);
    void open_server_editor(std::optional<size_t> index);
    void save_server_editor();
    void remove_server(size_t index);
    bool server_field_focused() const;
    bool confirm_reset(Hit::Kind action);
    void apply_settings();
    void reset_done(const char* title);
    void show_failure(const events::GameState& ev);
    void show_version_presence();
    void copy_pc_data();
    void update_ram(const MousePoint& at);
    std::string* focused_text();
    bool numeric_field_focused() const;
    void edit_number(char ch, bool backspace);

    HWND hwnd_;
    uint32_t dpi_;
    UiState state_;
    Renderer renderer_;
    Tray tray_;
    DiscordRpc discord_;
    EventChannel events_;
    std::shared_ptr<std::atomic<uint32_t>> login_ = std::make_shared<std::atomic<uint32_t>>(0);
    std::optional<uint8_t> link_launch_action_;
    MousePoint mouse_;
    uint64_t servers_time_ = 0;
    uint64_t accounts_time_ = 0;
    bool tracking_mouse_ = false;
};