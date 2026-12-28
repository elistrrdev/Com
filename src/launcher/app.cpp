#include "launcher/app.h"

#include "launcher/auth.h"
#include "launcher/minecraft.h"
#include "launcher/servers.h"
#include "launcher/updater.h"
#include "launcher/window.h"

namespace {

template <class... Fns>
struct Overloaded : Fns... {
    using Fns::operator()...;
};

float to_dip(int px, float scale) {
    return static_cast<float>(px) / scale;
}

}

App::App(HWND hwnd, uint32_t dpi, UiState state, Renderer renderer)
    : hwnd_(hwnd), dpi_(dpi), state_(std::move(state)), renderer_(std::move(renderer)), tray_(hwnd), discord_(state_.settings.discord_rpc) {
    show_version_presence();
    ping_servers();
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
    if (state_.remove_account_confirm) {
        if (state_.remove_account_confirm->ticks_left <= 1) {
            state_.remove_account_confirm.reset();
        } else {
            --state_.remove_account_confirm->ticks_left;
        }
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
            state_.ms_loading = false;
            state_.ms_code = std::move(ev.user_code);
            state_.ms_uri = std::move(ev.verification_uri);
            state_.ms_expires_left = ev.expires_in;
            state_.ms_error.clear();
            return false;
        },
        [&](events::MsSignedIn& ev) {
            on_signed_in(ev.account);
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
            state_.ms_loading = false;
            state_.ms_error = std::move(ev.message);
            return false;
        },
        [&](events::AvatarReady& ev) {
            renderer_.set_avatar(ev.uuid, ev.bgra);
            state_.avatars[ev.uuid] = std::move(ev.bgra);
            return false;
        },
        [&](events::ServerPing& ev) {
            if (ev.index < state_.servers.size()) {
                state_.servers[ev.index].online = ev.online;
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
        if (state_.settings.on_game_launch == 1) {
            ShowWindow(hwnd_, SW_MINIMIZE);
        } else if (state_.settings.on_game_launch == 2) {
            ShowWindow(hwnd_, SW_HIDE);
        }
        return false;
    }
    show_version_presence();
    if (was_running && state_.settings.on_game_close == 1) {
        show_window(hwnd_);
    }
    return was_running && state_.settings.on_game_close == 2 && ev.state == HeroState::Idle;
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
    if (tab == Tab::Servers) {
        ping_servers();
    }
    show_window(hwnd_);
    redraw();
}

void App::start_login() {
    state_.ms_modal_open = true;
    state_.ms_loading = true;
    state_.ms_error.clear();
    state_.ms_code.clear();
    auth::spawn_device_code_login(events_);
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
    state_.status_text = "Preparing " + version + "...";
    minecraft::spawn_launch({version, state_.settings, *account, std::move(server_addr)}, events_);
}

void App::add_server_from_input() {
    std::string addr(text::trim(state_.server_input));
    if (addr.empty()) {
        state_.push_toast("Enter a server address", "Example: play.example.net");
        return;
    }
    state_.servers.push_back({addr.substr(0, addr.find(':')), addr, std::nullopt});
    save_servers(state_.servers);
    state_.server_input.clear();
    ping_servers();
    state_.push_toast("Server added", "Pinging server...");
}

void App::ping_servers() {
    servers::spawn_ping_all(state_.servers, state_.settings.selected_version, events_);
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
    }
}

std::string* App::focused_text() {
    switch (state_.focused_field) {
    case TextField::ServerAddr:
        return &state_.server_input;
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
        state_.accounts_open = false;
        state_.ms_modal_open = false;
        state_.presets_open = false;
        state_.focused_field = TextField::None;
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
        if (state_.focused_field == TextField::ServerAddr) {
            add_server_from_input();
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
        if (state_.focused_field != TextField::ServerAddr) {
            state_.settings.save();
        }
        redraw();
    }
}