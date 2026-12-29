#include "launcher/app.h"

#include "launcher/auth.h"
#include "launcher/integration.h"
#include "launcher/minecraft.h"
#include "launcher/servers.h"
#include "launcher/servers_dat.h"
#include "launcher/updater.h"
#include "launcher/window.h"
#include "shared/files.h"

namespace {

template <class... Fns>
struct Overloaded : Fns... {
    using Fns::operator()...;
};

constexpr char RECOMMENDED_VERSION[] = "1.8.9";

template <class Confirm>
bool count_down(std::optional<Confirm>& confirm) {
    if (!confirm) {
        return false;
    }
    if (confirm->ticks_left <= 1) {
        confirm.reset();
    } else {
        --confirm->ticks_left;
    }
    return true;
}

void prompt_crash_report(const std::string& report) {
    std::thread([report] {
        std::wstring text = L"Minecraft crashed.\n\nDo you want to open the crash report?";
        if (MessageBoxW(nullptr, text.c_str(), L"Com Client", MB_YESNO | MB_ICONERROR | MB_SETFOREGROUND | MB_TOPMOST) == IDYES) {
            open_target(report);
        }
    }).detach();
}

float to_dip(int px, float scale) {
    return static_cast<float>(px) / scale;
}

}

App::App(HWND hwnd, uint32_t dpi, UiState state, Renderer renderer)
    : hwnd_(hwnd), dpi_(dpi), state_(std::move(state)), renderer_(std::move(renderer)), tray_(hwnd), discord_(state_.settings.discord_rpc) {
    show_version_presence();
    std::vector<ServerEntry> old_servers = load_old_servers();
    if (!old_servers.empty() && servers_dat::add_missing(state_.settings.active_game_dir(), old_servers)) {
        remove_old_servers();
    }
    reload_servers();
    for (const Account& acc : state_.accounts.accounts) {
        auth::spawn_avatar_fetch(acc.uuid, events_);
    }
    updater::spawn_check(events_);
}

void App::redraw() const {
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void App::paint() {
    renderer_.draw(hwnd_, dpi_, state_);
}

void App::resize(uint32_t w, uint32_t h) {
    renderer_.resize(w, h, dpi_);
}

void App::set_dpi(uint32_t dpi, uint32_t w, uint32_t h) {
    dpi_ = std::max(dpi, 96u);
    renderer_.resize(w, h, dpi_);
}

MousePoint App::mouse_point(LPARAM lp) const {
    RECT rc{};
    GetClientRect(hwnd_, &rc);
    float scale = static_cast<float>(dpi_) / 96.0f;
    return {
        to_dip(static_cast<short>(LOWORD(lp)), scale),
        to_dip(static_cast<short>(HIWORD(lp)), scale),
        to_dip(rc.right - rc.left, scale),
        to_dip(rc.bottom - rc.top, scale),
    };
}

void App::tick() {
    bool dirty = false;
    if (state_.toast) {
        if (state_.toast->ticks_left <= 1) {
            state_.toast.reset();
        } else {
            --state_.toast->ticks_left;
        }
        dirty = true;
    }
    if (state_.ms_modal_open && state_.ms_expires_left > 0) {
        --state_.ms_expires_left;
        dirty = true;
    }
    dirty |= count_down(state_.remove_account_confirm);
    dirty |= count_down(state_.remove_server_confirm);
    dirty |= count_down(state_.reset_confirm);
    bool idle = state_.active_tab == Tab::Servers && !state_.server_editor;
    if (idle && files::modified_time(servers_dat::path(state_.settings.active_game_dir())) != servers_time_) {
        reload_servers();
        dirty = true;
    }
    if (dirty) {
        redraw();
    }
}

void App::drain_events() {
    bool dirty = false;
    bool close = false;
    while (auto ev = events_.try_recv()) {
        dirty = true;
        close = handle_event(*ev) || close;
    }
    if (dirty) {
        redraw();
    }
    if (close) {
        DestroyWindow(hwnd_);
    }
}

bool App::handle_event(AppEvent& event) {
    return std::visit(Overloaded{
        [&](events::Status& ev) {
            state_.status_text = std::move(ev.text);
            return false;
        },
        [&](events::Toast& ev) {
            state_.push_toast(std::move(ev.title), std::move(ev.subtitle));
            return false;
        },
        [&](events::MsDeviceCode& ev) {
            if (ev.login != *login_) {
                return false;
            }
            state_.ms_loading = false;
            state_.ms_code = std::move(ev.user_code);
            state_.ms_uri = std::move(ev.verification_uri);
            state_.ms_expires_left = ev.expires_in;
            state_.ms_error.clear();
            return false;
        },
        [&](events::MsSignedIn& ev) {
            if (ev.login == *login_) {
                on_signed_in(ev.account);
            }
            return false;
        },
        [&](events::MsTokenRefreshed& ev) {
            if (Account* existing = state_.accounts.find(ev.account.uuid)) {
                *existing = std::move(ev.account);
                state_.accounts.save();
            }
            return false;
        },
        [&](events::MsAuthError& ev) {
            if (ev.login == *login_) {
                state_.ms_loading = false;
                state_.ms_error = std::move(ev.message);
            }
            return false;
        },
        [&](events::AvatarReady& ev) {
            renderer_.set_avatar(ev.uuid, ev.bgra);
            state_.avatars[ev.uuid] = std::move(ev.bgra);
            return false;
        },
        [&](events::ServerPing& ev) {
            for (ServerEntry& server : state_.servers) {
                if (server.address == ev.address) {
                    server.online = ev.online;
                    server.ping = ev.reachable ? PingState::Online : PingState::Offline;
                    if (server.icon.empty()) {
                        server.icon = ev.icon;
                    }
                }
            }
            return false;
        },
        [&](events::GameState& ev) { return on_game_state(ev); },
        [&](events::UpdateStarting&) { return true; },
    }, event);
}

void App::on_signed_in(const Account& account) {
    auto& list = state_.accounts.accounts;
    if (Account* existing = state_.accounts.find(account.uuid)) {
        *existing = account;
        state_.accounts.selected = static_cast<size_t>(existing - list.data());
    } else {
        list.push_back(account);
        state_.accounts.selected = list.size() - 1;
    }
    state_.accounts.save();
    auth::spawn_avatar_fetch(account.uuid, events_);
    state_.ms_modal_open = false;
    state_.ms_loading = false;
    state_.push_toast("Successfully logged in!", "Ready to launch Com Client");
}

bool App::on_game_state(const events::GameState& ev) {
    bool was_running = state_.hero_state == HeroState::Running;
    state_.hero_state = ev.state;
    state_.status_text = ev.message;
    if (ev.state == HeroState::Running) {
        discord_.update("Playing Minecraft", "Com " + state_.settings.selected_version);
        uint8_t action = link_launch_action_.value_or(state_.settings.on_game_launch);
        if (action == 1) {
            ShowWindow(hwnd_, SW_MINIMIZE);
        } else if (action == 2) {
            ShowWindow(hwnd_, SW_HIDE);
        }
        return false;
    }
    show_version_presence();
    bool failed = ev.state == HeroState::Crashed || ev.state == HeroState::Error;
    if ((was_running && state_.settings.on_game_close == 1) || (failed && !IsWindowVisible(hwnd_))) {
        show_window(hwnd_);
    }
    if (was_running && ev.state == HeroState::Crashed) {
        show_failure(ev);
    }
    return was_running && state_.settings.on_game_close == 2 && ev.state == HeroState::Idle;
}

void App::show_failure(const events::GameState& ev) const {
    const Settings& s = state_.settings;
    if (ev.crash_report.empty()) {
        std::string log = files::join(s.active_game_dir(), "logs\\latest.log");
        if (s.on_game_error == 1 && files::exists(log)) {
            open_target(log);
        }
        return;
    }
    if (s.on_game_crash == 0) {
        prompt_crash_report(ev.crash_report);
    } else if (s.on_game_crash == 1) {
        open_target(ev.crash_report);
    }
}

void App::open_link(const std::string& link) {
    show_window(hwnd_);
    auto parsed = integration::parse_link(link);
    if (!parsed) {
        state_.push_toast("Unknown link", "Com Client could not open this link.");
        redraw();
        return;
    }
    if (!state_.hero_busy()) {
        if (!parsed->version.empty()) {
            state_.settings.selected_version = parsed->version;
        } else if (state_.settings.deep_link_version == 1) {
            state_.settings.selected_version = RECOMMENDED_VERSION;
        }
    }
    start_launch(parsed->server.empty() ? std::nullopt : std::optional(parsed->server));
    if (state_.hero_state == HeroState::Launching && state_.settings.deep_link_behavior > 0) {
        link_launch_action_ = static_cast<uint8_t>(state_.settings.deep_link_behavior - 1);
    }
    redraw();
}

void App::tray_command(UINT cmd) {
    switch (cmd) {
    case CMD_HOME:
        set_tab(Tab::Home);
        break;
    case CMD_SERVERS:
        set_tab(Tab::Servers);
        break;
    case CMD_SETTINGS:
        set_tab(Tab::Settings);
        break;
    case CMD_ABOUT:
        set_tab(Tab::About);
        break;
    case CMD_SHOW:
        show_window(hwnd_);
        break;
    case CMD_QUIT:
        DestroyWindow(hwnd_);
        break;
    }
}

void App::set_tab(Tab tab) {
    state_.active_tab = tab;
    state_.accounts_open = false;
    state_.presets_open = false;
    state_.focused_field = TextField::None;
    state_.scroll_settings = 0.0f;
    state_.server_editor.reset();
    if (tab == Tab::Servers) {
        reload_servers(true);
    }
    show_window(hwnd_);
    redraw();
}

void App::start_login() {
    state_.ms_modal_open = true;
    state_.ms_loading = true;
    state_.ms_error.clear();
    state_.ms_code.clear();
    auth::spawn_device_code_login(login_, events_);
}

void App::cancel_login() {
    ++*login_;
    state_.ms_loading = false;
}

void App::close_modal() {
    if (state_.ms_modal_open) {
        cancel_login();
    }
    state_.ms_modal_open = false;
    state_.accounts_open = false;
}

void App::apply_settings() {
    integration::sync_startup(state_.settings);
    discord_.set_mode(state_.settings.discord_rpc);
    show_version_presence();
}

void App::start_launch(std::optional<std::string> server_addr) {
    if (state_.hero_state == HeroState::Launching) {
        state_.push_toast("Already launching", "Please wait while Minecraft prepares");
        return;
    }
    if (state_.hero_state == HeroState::Running) {
        state_.push_toast("Already running", "Close Minecraft before launching again");
        return;
    }
    const Account* account = state_.accounts.active();
    if (!account) {
        start_login();
        return;
    }
    const std::string& version = state_.settings.selected_version;
    state_.active_tab = Tab::Home;
    state_.hero_state = HeroState::Launching;
    link_launch_action_.reset();
    state_.status_text = "Preparing " + version + "...";
    minecraft::spawn_launch({version, state_.settings, *account, std::move(server_addr)}, events_);
}

void App::reload_servers(bool ping_all) {
    std::string dir = state_.settings.active_game_dir();
    servers_time_ = files::modified_time(servers_dat::path(dir));
    auto loaded = servers_dat::load(dir);
    if (!loaded) {
        state_.push_toast("Servers unavailable", loaded.error);
        state_.servers.clear();
        return;
    }
    for (ServerEntry& server : *loaded) {
        for (const ServerEntry& known : state_.servers) {
            if (known.address == server.address) {
                server.ping = ping_all ? PingState::Checking : known.ping;
                server.online = known.online;
                server.icon = server.icon.empty() ? known.icon : server.icon;
            }
        }
    }
    state_.servers = std::move(*loaded);
    state_.remove_server_confirm.reset();
    state_.scroll_servers = std::min(state_.scroll_servers, state_.max_scroll_servers());
    servers::spawn_pings(state_.servers, state_.settings.selected_version, events_);
}

void App::open_server_editor(std::optional<size_t> index) {
    ServerEditor editor;
    if (index) {
        if (*index >= state_.servers.size()) {
            return;
        }
        editor = {index, state_.servers[*index].name, state_.servers[*index].address};
    } else {
        state_.scroll_servers = 0.0f;
    }
    state_.server_editor = std::move(editor);
    state_.remove_server_confirm.reset();
    state_.focused_field = TextField::ServerName;
}

void App::save_server_editor() {
    if (!state_.server_editor) {
        return;
    }
    const ServerEditor& editor = *state_.server_editor;
    ServerEntry server;
    server.address = text::trim(editor.address);
    server.name = text::trim(editor.name);
    if (server.address.empty()) {
        state_.focused_field = TextField::ServerAddr;
        state_.push_toast("Enter a server address", "Example: play.example.net");
        return;
    }
    if (server.name.empty()) {
        server.name = server.address;
    }
    bool known = std::any_of(state_.servers.begin(), state_.servers.end(), [&](const ServerEntry& s) { return text::iequals(s.address, server.address); });
    if (!editor.index && known) {
        state_.push_toast("Already in the list", server.address);
        return;
    }
    std::string dir = state_.settings.active_game_dir();
    auto saved = editor.index ? servers_dat::edit(dir, *editor.index, state_.servers[*editor.index], server) : servers_dat::add_missing(dir, {server});
    if (!saved) {
        state_.push_toast("Not saved", saved.error);
    }
    state_.server_editor.reset();
    state_.focused_field = TextField::None;
    reload_servers();
}

bool App::server_field_focused() const {
    return state_.focused_field == TextField::ServerName || state_.focused_field == TextField::ServerAddr;
}

void App::show_version_presence() {
    discord_.update("In Com Launcher", "Version " + state_.settings.selected_version);
}

void App::update_ram(const MousePoint& at) {
    D2D1_RECT_F sr = ram_slider_rect(at.w, state_.scroll_settings);
    float frac = std::clamp((at.x - sr.left) / std::max(sr.right - sr.left, 1.0f), 0.0f, 1.0f);
    float max_ram = static_cast<float>(state_.max_ram_mb());
    float raw = 512.0f + frac * (max_ram - 512.0f);
    state_.settings.ram_mb = static_cast<uint32_t>(std::clamp(std::round(raw / 256.0f) * 256.0f, 512.0f, max_ram));
    state_.settings.save();
}

void App::mouse_move(LPARAM lp) {
    MousePoint at = mouse_point(lp);
    if (!tracking_mouse_) {
        TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd_, 0};
        TrackMouseEvent(&tme);
        tracking_mouse_ = true;
    }
    if (state_.ram_dragging) {
        update_ram(at);
        redraw();
        return;
    }
    Hit hit = renderer_.hit_test(state_, at.x, at.y, at.w, at.h);
    if (hit == state_.hover) {
        return;
    }
    state_.hover = hit;
    if (hit != Hit::HeroMain) {
        state_.hero_pressed = false;
    }
    redraw();
}

void App::mouse_leave() {
    tracking_mouse_ = false;
    if (state_.hover != Hit::None || state_.hero_pressed) {
        state_.hover = Hit::None;
        state_.hero_pressed = false;
        redraw();
    }
}

void App::mouse_down(LPARAM lp) {
    MousePoint at = mouse_point(lp);
    Hit hit = renderer_.hit_test(state_, at.x, at.y, at.w, at.h);
    state_.hero_pressed = hit == Hit::HeroMain;
    click(hit, at);
}

void App::mouse_up() {
    if (state_.ram_dragging) {
        state_.ram_dragging = false;
        ReleaseCapture();
    }
    if (state_.hero_pressed) {
        state_.hero_pressed = false;
        redraw();
    }
}

void App::mouse_wheel(float notches) {
    if (state_.active_tab == Tab::Settings) {
        state_.scroll_settings = std::clamp(state_.scroll_settings - notches * 36.0f, 0.0f, state_.max_scroll_settings());
        redraw();
    } else if (state_.active_tab == Tab::Servers) {
        state_.scroll_servers = std::clamp(state_.scroll_servers - notches * 42.0f, 0.0f, state_.max_scroll_servers());
        redraw();
    }
}

std::string* App::focused_text() {
    switch (state_.focused_field) {
    case TextField::ServerName:
        return state_.server_editor ? &state_.server_editor->name : nullptr;
    case TextField::ServerAddr:
        return state_.server_editor ? &state_.server_editor->address : nullptr;
    case TextField::JvmArgs:
        return &state_.settings.jvm_args;
    case TextField::PreLaunch:
        return &state_.settings.pre_launch_cmd;
    case TextField::Wrapper:
        return &state_.settings.wrapper_cmd;
    case TextField::PostExit:
        return &state_.settings.post_exit_cmd;
    default:
        return nullptr;
    }
}

bool App::numeric_field_focused() const {
    return state_.focused_field == TextField::RamMb || state_.focused_field == TextField::ResW || state_.focused_field == TextField::ResH;
}

void App::edit_number(char ch, bool backspace) {
    Settings& s = state_.settings;
    bool ram = state_.focused_field == TextField::RamMb;
    uint32_t& value = ram ? s.ram_mb : state_.focused_field == TextField::ResW ? s.res_width : s.res_height;
    uint32_t limit = ram ? state_.max_ram_mb() : state_.focused_field == TextField::ResW ? 7680 : 4320;
    std::string digits = std::to_string(value);
    if (backspace) {
        digits.pop_back();
    } else if (ch >= '0' && ch <= '9' && digits.size() < 5) {
        digits.push_back(ch);
    } else {
        return;
    }
    value = std::min(text::parse_u32(digits).value_or(0), limit);
    s.save();
}

bool App::key_down(WPARAM key) {
    bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    if (ctrl && key == 'W') {
        DestroyWindow(hwnd_);
        return true;
    }
    if (key == VK_ESCAPE) {
        close_modal();
        state_.presets_open = false;
        state_.server_editor.reset();
        state_.focused_field = TextField::None;
        redraw();
        return true;
    }
    if (key == VK_TAB && server_field_focused()) {
        state_.focused_field = state_.focused_field == TextField::ServerName ? TextField::ServerAddr : TextField::ServerName;
        redraw();
        return true;
    }
    if (ctrl && key == 'V') {
        std::string pasted = read_clipboard(hwnd_);
        std::erase_if(pasted, [](char c) { return c == '\r' || c == '\n'; });
        std::string* field = focused_text();
        if (field && !pasted.empty()) {
            *field += pasted;
            state_.settings.save();
            redraw();
        }
        return true;
    }
    if (key == VK_RETURN) {
        if (server_field_focused()) {
            save_server_editor();
        } else {
            state_.focused_field = TextField::None;
        }
        redraw();
        return true;
    }
    if (key == VK_BACK) {
        if (numeric_field_focused()) {
            edit_number('\0', true);
            redraw();
        } else if (std::string* field = focused_text()) {
            text::pop_char(*field);
            state_.settings.save();
            redraw();
        }
        return true;
    }
    return false;
}

void App::type_char(wchar_t ch) {
    if (ch < 0x20 || (ch >= 0x7f && ch < 0xa0) || IS_HIGH_SURROGATE(ch) || IS_LOW_SURROGATE(ch)) {
        return;
    }
    if (numeric_field_focused()) {
        edit_number(ch < 0x80 ? static_cast<char>(ch) : '\0', false);
        redraw();
        return;
    }
    std::string* field = focused_text();
    if (field && field->size() < 160) {
        *field += narrow(std::wstring_view(&ch, 1));
        if (!server_field_focused()) {
            state_.settings.save();
        }
        redraw();
    }
}