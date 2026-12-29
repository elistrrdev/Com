#include "launcher/app.h"
#include "launcher/integration.h"
#include "launcher/layout.h"
#include "launcher/options_sync.h"
#include "launcher/servers_dat.h"
#include "launcher/window.h"
#include "shared/files.h"
#include "shared/paths.h"
#include "shared/version.h"

namespace {

void open_dir(const std::string& dir) {
    files::create_dirs(dir);
    open_target(dir);
}

void clear_dir(const std::string& dir) {
    files::remove_tree(dir);
    paths::ensure_data_layout();
}

bool is_reset(Hit::Kind kind) {
    return kind >= Hit::ResetCfg && kind <= Hit::ResetEverything;
}

}

void App::toggle_menu(Menu before, Menu menu) {
    state_.menu = before == menu ? Menu::None : menu;
}

void App::click(Hit hit, const MousePoint& at) {
    Menu menu = state_.menu;
    leave_field();
    state_.menu = Menu::None;

    switch (hit.kind) {
    case Hit::DragBar:
        ReleaseCapture();
        SendMessageW(hwnd_, WM_NCLBUTTONDOWN, HTCAPTION, 0);
        return;
    case Hit::Minimize:
        ShowWindow(hwnd_, SW_MINIMIZE);
        return;
    case Hit::Close:
        DestroyWindow(hwnd_);
        return;
    case Hit::TabHome:
        set_tab(Tab::Home);
        break;
    case Hit::TabServers:
        set_tab(Tab::Servers);
        break;
    case Hit::TabSettings:
        set_tab(Tab::Settings);
        break;
    case Hit::Accounts:
        if (state_.accounts.active()) {
            toggle_menu(menu, Menu::Accounts);
        } else {
            start_login();
        }
        break;
    case Hit::LaunchArrow:
        if (!state_.hero_busy()) {
            toggle_menu(menu, Menu::LaunchVersion);
        }
        break;
    case Hit::SrvVersion:
        if (!state_.hero_busy()) {
            toggle_menu(menu, Menu::ServersVersion);
        }
        break;
    case Hit::SetPresetsBtn:
        toggle_menu(menu, Menu::Presets);
        break;
    case Hit::VersionItem:
        if (hit.index < std::size(VERSIONS)) {
            set_version(VERSIONS[hit.index]);
        }
        break;
    case Hit::Field:
        state_.focused_field = static_cast<TextField>(hit.index);
        break;
    case Hit::LaunchMain:
        if (!state_.hero_busy()) {
            start_launch(std::nullopt);
        }
        break;
    case Hit::OpenReport:
        open_target(state_.report_file);
        break;
    case Hit::ToastClose:
        state_.toast.reset();
        break;
    default:
        click_accounts(hit);
        click_servers(hit);
        click_settings(hit, at);
        click_reset(hit);
        click_about(hit);
        break;
    }
    update_hover();
    redraw();
}

void App::click_accounts(Hit hit) {
    AccountsStore& store = state_.accounts;
    bool uses_list = hit.kind == Hit::AccountsSelect || hit.kind == Hit::AccountsRemove;
    if (uses_list && check_accounts_file()) {
        state_.menu = Menu::Accounts;
        return;
    }
    switch (hit.kind) {
    case Hit::AccountsSelect:
        if (hit.index < store.accounts.size()) {
            store.selected = hit.index;
            save_accounts();
        }
        break;
    case Hit::AccountsRemove:
        if (hit.index >= store.accounts.size()) {
            break;
        }
        if (!state_.removing_account(hit.index)) {
            state_.remove_account_confirm = RemoveConfirm{hit.index, 4};
            state_.menu = Menu::Accounts;
            break;
        }
        state_.avatars.erase(store.accounts[hit.index].uuid);
        store.accounts.erase(store.accounts.begin() + static_cast<ptrdiff_t>(hit.index));
        state_.remove_account_confirm.reset();
        if (store.accounts.empty()) {
            store.selected.reset();
        } else {
            size_t selected = store.selected.value_or(0);
            store.selected = selected == hit.index ? 0 : selected > hit.index ? selected - 1 : selected;
            state_.menu = Menu::Accounts;
        }
        save_accounts();
        break;
    case Hit::AccountsAddMs:
        start_login();
        break;
    case Hit::ModalClose:
        close_modal();
        break;
    case Hit::ModalCopyCode:
        if (!state_.ms_code.empty()) {
            copy_clipboard(hwnd_, state_.ms_code);
            state_.push_toast("Code copied", state_.ms_code);
        }
        break;
    case Hit::ModalRetry:
        start_login();
        break;
    case Hit::ModalOpenLink:
        open_target(state_.ms_uri);
        break;
    default:
        break;
    }
}

void App::click_servers(Hit hit) {
    switch (hit.kind) {
    case Hit::SrvAdd:
        open_server_editor(std::nullopt);
        break;
    case Hit::SrvEdit:
        open_server_editor(hit.index);
        break;
    case Hit::SrvSave:
        save_server_editor();
        break;
    case Hit::SrvCancel:
        state_.server_editor.reset();
        break;
    case Hit::SrvRefresh:
        state_.server_editor.reset();
        reload_servers(true);
        break;
    case Hit::SrvPlay:
    case Hit::QuickServer:
        if (hit.index < state_.servers.size()) {
            start_launch(state_.servers[hit.index].address);
        }
        break;
    case Hit::SrvDelete:
        remove_server(hit.index);
        break;
    default:
        break;
    }
}

void App::remove_server(size_t index) {
    if (index >= state_.servers.size()) {
        return;
    }
    const ServerEntry server = state_.servers[index];
    if (!state_.removing_server(index)) {
        state_.remove_server_confirm = RemoveConfirm{index, 4};
        return;
    }
    state_.server_editor.reset();
    if (auto removed = servers_dat::remove(state_.settings.active_game_dir(), index, server); !removed) {
        state_.push_error("Not removed", removed.error);
    }
    reload_servers();
}

void App::click_folder(Hit hit) {
    Settings& s = state_.settings;
    bool game = hit.kind == Hit::SetGameDir;
    bool downloads = hit.kind == Hit::SetDownloadsDir;
    std::string& dir = game ? s.game_dir : downloads ? s.downloads_dir : s.jre_dir;
    if (hit.index == FOLDER_OPEN) {
        open_dir(dir);
        return;
    }
    if (state_.hero_busy()) {
        state_.push_error("Minecraft is running", "Close it first, then change the folder.");
        return;
    }
    if (hit.index == FOLDER_RESET) {
        dir = game ? paths::game_dir() : downloads ? paths::downloads_dir() : paths::jre_dir();
    } else if (auto picked = pick_folder(hwnd_, dir)) {
        dir = *picked;
        state_.push_toast("Folder changed", game ? "Your worlds stay in the old folder." : downloads ? "Assets are downloaded there on the next launch." : "Java 8 is downloaded there on the next launch.");
    }
    s.save();
    if (game) {
        reload_servers();
    }
}

bool App::confirm_reset(Hit::Kind action) {
    if (state_.reset_armed(action)) {
        state_.reset_confirm.reset();
        return true;
    }
    state_.reset_confirm = ResetConfirm{action, 5};
    return false;
}

void App::set_settings_sub(SettingsSub sub) {
    if (sub == SettingsSub::About) {
        state_.sysinfo.update_java(state_.settings.active_java_dir());
    }
    state_.reset_confirm.reset();
    state_.settings_sub = sub;
    state_.scroll_settings = 0.0f;
}

void App::click_settings(Hit hit, const MousePoint& at) {
    Settings& s = state_.settings;
    uint8_t choice = static_cast<uint8_t>(hit.index);
    auto set = [&](auto& field, auto value) {
        field = static_cast<std::remove_reference_t<decltype(field)>>(value);
        s.save();
    };
    switch (hit.kind) {
    case Hit::SetAdvanced:
        s.show_advanced = !s.show_advanced;
        state_.scroll_settings = std::min(state_.scroll_settings, state_.max_scroll_settings());
        s.save();
        break;
    case Hit::SetSub:
        set_settings_sub(static_cast<SettingsSub>(hit.index));
        break;
    case Hit::SetPrealloc:
        set(s.preallocate, !s.preallocate);
        break;
    case Hit::SetRamSlider:
        state_.ram_dragging = true;
        SetCapture(hwnd_);
        update_ram(at);
        break;
    case Hit::SetFullscreen:
        set(s.fullscreen, !s.fullscreen);
        break;
    case Hit::SetPresetItem:
        if (hit.index < std::size(RES_PRESETS)) {
            s.res_width = RES_PRESETS[hit.index].width;
            s.res_height = RES_PRESETS[hit.index].height;
            s.save();
        }
        break;
    case Hit::SetIntelFlag:
        set(s.intel_perf_flag, !s.intel_perf_flag);
        break;
    case Hit::SetGameErr:
        set(s.on_game_error, choice);
        break;
    case Hit::SetGameCrash:
        set(s.on_game_crash, choice);
        break;
    case Hit::SetOnLaunch:
        set(s.on_game_launch, choice);
        break;
    case Hit::SetOnClose:
        set(s.on_game_close, choice);
        break;
    case Hit::SetDiscord:
        set(s.discord_rpc, choice);
        discord_.set_mode(choice);
        show_version_presence();
        break;
    case Hit::SetAnimations:
        set(s.animations, !s.animations);
        break;
    case Hit::SetStartup:
        set(s.on_system_startup, choice);
        integration::sync_startup(s);
        break;
    case Hit::SetDeepBehavior:
        set(s.deep_link_behavior, choice);
        break;
    case Hit::SetDeepVersion:
        set(s.deep_link_version, choice);
        break;
    case Hit::SetGameDir:
    case Hit::SetDownloadsDir:
    case Hit::SetJreDir:
        click_folder(hit);
        break;
    default:
        break;
    }
}

void App::reset_done(const char* title) {
    state_.push_toast(title, "Back to default.");
}

void App::click_reset(Hit hit) {
    if (!is_reset(hit.kind)) {
        return;
    }
    if (state_.hero_busy()) {
        state_.push_error("Minecraft is running", "Close it first, then reset.");
        return;
    }
    if (hit.kind >= Hit::ResetGameDir && !confirm_reset(hit.kind)) {
        return;
    }
    constexpr char AGAIN[] = "Downloaded again on the next launch.";
    switch (hit.kind) {
    case Hit::ResetCfg:
        state_.settings.reset_game();
        reset_done("Game settings reset");
        break;
    case Hit::ResetGameCfg:
        options_sync::reset(state_.settings.active_game_dir());
        reset_done("Minecraft settings reset");
        break;
    case Hit::ResetAssets:
        clear_dir(state_.settings.active_assets_dir());
        state_.push_toast("Assets deleted", AGAIN);
        break;
    case Hit::ResetDownloads:
        clear_dir(paths::downloads_dir());
        clear_dir(paths::libraries_dir());
        clear_dir(paths::versions_dir());
        state_.push_toast("Downloads deleted", AGAIN);
        break;
    case Hit::ResetJre:
        clear_dir(state_.settings.active_java_dir());
        state_.push_toast("Java deleted", AGAIN);
        break;
    case Hit::ResetLauncherCfg:
        state_.settings.reset_launcher();
        apply_settings();
        reload_servers();
        reset_done("Launcher settings reset");
        break;
    case Hit::ResetGameDir:
        clear_dir(paths::game_dir());
        reload_servers();
        state_.push_toast("Game folder cleared", {});
        break;
    case Hit::ResetSettings:
        state_.settings = Settings();
        state_.settings.save();
        apply_settings();
        reload_servers();
        reset_done("All settings reset");
        break;
    default:
        clear_dir(paths::data_root());
        state_.settings = Settings();
        state_.settings.save();
        apply_settings();
        state_.accounts = {};
        reload_servers();
        state_.push_toast("Everything reset", {});
        break;
    }
    state_.scroll_settings = std::min(state_.scroll_settings, state_.max_scroll_settings());
}

void App::copy_pc_data() {
    std::string out = std::string("Com Client ") + version::APP_VERSION;
    for (const auto& [label, value] : state_.sysinfo.lines()) {
        out += "\r\n" + std::string(label) + ": " + value;
    }
    copy_clipboard(hwnd_, out);
    state_.push_toast("Copied", {});
}

void App::click_about(Hit hit) {
    if (hit == Hit::AboutCopy) {
        copy_pc_data();
        return;
    }
    if (hit.kind != Hit::AboutLink || hit.index >= std::size(ABOUT_LINKS)) {
        return;
    }
    std::string logs = files::join(state_.settings.active_game_dir(), "logs");
    std::string latest = files::join(logs, "latest.log");
    switch (ABOUT_LINKS[hit.index].id) {
    case LINK_DISCORD:
    case LINK_SUPPORT:
        open_target(version::DISCORD_INVITE_URL);
        break;
    case LINK_GITHUB:
    case LINK_DOCS:
    case LINK_FAQ:
        open_target(version::REPO_URL);
        break;
    case LINK_LATEST_LOG:
        if (files::exists(latest)) {
            open_target(latest);
        } else {
            state_.push_toast("No log yet", "Launch Minecraft once.");
        }
        break;
    case LINK_LOG_FOLDER:
        open_dir(logs);
        break;
    }
}