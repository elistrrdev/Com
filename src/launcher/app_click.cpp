#include "launcher/app.h"
#include "launcher/integration.h"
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
    return kind >= Hit::ResetCfg && kind <= Hit::ResetLauncherFull;
}

}

void App::click(Hit hit, const MousePoint& at) {
    state_.focused_field = TextField::None;
    if (hit != Hit::SetPresetsBtn) {
        state_.presets_open = false;
    }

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
    case Hit::TabAbout:
        set_tab(Tab::About);
        break;
    case Hit::GearShortcut:
        state_.active_tab = Tab::Settings;
        set_settings_sub(SettingsSub::Game);
        break;
    case Hit::HeroMain:
        start_launch(std::nullopt);
        break;
    case Hit::HeroChevron:
        if (!state_.hero_busy()) {
            state_.toggle_version();
            if (state_.hero_state != HeroState::Idle) {
                state_.hero_state = HeroState::Idle;
                state_.status_text = "Launch game to view details.";
            }
            show_version_presence();
        }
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
    redraw();
}

void App::click_accounts(Hit hit) {
    AccountsStore& store = state_.accounts;
    switch (hit.kind) {
    case Hit::Accounts:
        state_.accounts_open = !state_.accounts_open;
        break;
    case Hit::AccountsSelect:
        if (hit.index < store.accounts.size()) {
            store.selected = hit.index;
            store.save();
        }
        state_.accounts_open = false;
        break;
    case Hit::AccountsRemove:
        if (hit.index >= store.accounts.size()) {
            break;
        }
        if (state_.remove_account_confirm && state_.remove_account_confirm->index == hit.index) {
            state_.avatars.erase(store.accounts[hit.index].uuid);
            store.accounts.erase(store.accounts.begin() + static_cast<ptrdiff_t>(hit.index));
            state_.remove_account_confirm.reset();
            store.selected = store.accounts.empty() ? std::nullopt : std::optional<size_t>(0);
            store.save();
        } else {
            state_.remove_account_confirm = RemoveConfirm{hit.index, 3};
        }
        break;
    case Hit::AccountsAddMs:
        state_.accounts_open = false;
        state_.ms_expires_left = 900;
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
        state_.ms_expires_left = 900;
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
    case Hit::SrvInput:
        state_.focused_field = TextField::ServerAddr;
        break;
    case Hit::SrvAdd:
        add_server_from_input();
        break;
    case Hit::SrvSync:
        sync_servers();
        break;
    case Hit::SrvRefresh:
        ping_servers();
        state_.push_toast("Refreshing", "Pinging saved servers...");
        break;
    case Hit::SrvPlay:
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
    const std::string name = state_.servers[index].name;
    if (!state_.remove_server_confirm || state_.remove_server_confirm->index != index) {
        state_.remove_server_confirm = RemoveConfirm{index, 4};
        state_.push_toast("Remove " + name + "?", "Click the X again to remove it.");
        return;
    }
    state_.remove_server_confirm.reset();
    state_.servers.erase(state_.servers.begin() + static_cast<ptrdiff_t>(index));
    state_.scroll_servers = std::min(state_.scroll_servers, state_.max_scroll_servers());
    save_servers(state_.servers);
    state_.push_toast("Server removed", name);
}

void App::sync_servers() {
    if (state_.hero_busy()) {
        state_.push_toast("Minecraft is running", "Close it first, then sync again.");
        return;
    }
    auto added = servers_dat::add_missing(state_.servers, state_.settings.active_game_dir());
    if (!added) {
        state_.push_toast("Sync failed", added.error);
    } else if (*added == 0) {
        state_.push_toast("Already synced", "All servers are in the in-game list.");
    } else {
        state_.push_toast("Synced", "Added " + std::to_string(*added) + " to the in-game list.");
    }
}

void App::pick_dir(std::string& dir, const char* note) {
    if (state_.hero_busy()) {
        state_.push_toast("Minecraft is running", "Close it first, then change the folder.");
        return;
    }
    if (auto picked = pick_folder(hwnd_, dir)) {
        dir = *picked;
        state_.settings.save();
        state_.push_toast("Folder changed", note);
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
    case Hit::SetSubGame:
        set_settings_sub(SettingsSub::Game);
        break;
    case Hit::SetSubLauncher:
        set_settings_sub(SettingsSub::Launcher);
        break;
    case Hit::SetSubReset:
        set_settings_sub(SettingsSub::Reset);
        state_.reset_confirm.reset();
        break;
    case Hit::SetPrealloc:
        set(s.preallocate, !s.preallocate);
        break;
    case Hit::SetRamSlider:
        state_.ram_dragging = true;
        SetCapture(hwnd_);
        update_ram(at);
        break;
    case Hit::SetRamBox:
        state_.focused_field = TextField::RamMb;
        break;
    case Hit::SetFullscreen:
        set(s.fullscreen, !s.fullscreen);
        break;
    case Hit::SetResW:
        state_.focused_field = TextField::ResW;
        break;
    case Hit::SetResH:
        state_.focused_field = TextField::ResH;
        break;
    case Hit::SetPresetsBtn:
        state_.presets_open = !state_.presets_open;
        break;
    case Hit::SetPresetItem:
        if (hit.index < std::size(RES_PRESETS)) {
            s.res_width = RES_PRESETS[hit.index].width;
            s.res_height = RES_PRESETS[hit.index].height;
            s.save();
        }
        state_.presets_open = false;
        break;
    case Hit::SetIntelFlag:
        set(s.intel_perf_flag, !s.intel_perf_flag);
        break;
    case Hit::SetJvmInput:
        state_.focused_field = TextField::JvmArgs;
        break;
    case Hit::SetGameErr:
        set(s.on_game_error, (s.on_game_error + 1) % 2);
        break;
    case Hit::SetGameCrash:
        set(s.on_game_crash, (s.on_game_crash + 1) % 3);
        break;
    case Hit::SetCmdPre:
        state_.focused_field = TextField::PreLaunch;
        break;
    case Hit::SetCmdWrap:
        state_.focused_field = TextField::Wrapper;
        break;
    case Hit::SetCmdPost:
        state_.focused_field = TextField::PostExit;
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
    case Hit::SetGameDirOpen:
        open_dir(s.game_dir);
        break;
    case Hit::SetGameDirReset:
        set(s.game_dir, paths::game_dir());
        break;
    case Hit::SetGameDirPick:
        pick_dir(s.game_dir, "Your worlds stay in the old folder.");
        break;
    case Hit::SetDownloadsDirOpen:
        open_dir(s.downloads_dir);
        break;
    case Hit::SetDownloadsDirReset:
        set(s.downloads_dir, paths::downloads_dir());
        break;
    case Hit::SetDownloadsDirPick:
        pick_dir(s.downloads_dir, "Assets are downloaded there on the next launch.");
        break;
    case Hit::SetJreDirOpen:
        open_dir(s.jre_dir);
        break;
    case Hit::SetJreDirReset:
        set(s.jre_dir, paths::jre_dir());
        break;
    case Hit::SetJreDirPick:
        pick_dir(s.jre_dir, "Java 8 is downloaded there on the next launch.");
        break;
    default:
        break;
    }
}

void App::click_reset(Hit hit) {
    if (is_reset(hit.kind) && state_.hero_busy()) {
        state_.push_toast("Minecraft is running", "Close it first, then reset.");
        return;
    }
    switch (hit.kind) {
    case Hit::ResetCfg:
        state_.settings.reset_game();
        state_.push_toast("Config reset", "Game settings restored to default");
        break;
    case Hit::ResetGameCfg:
        options_sync::reset(state_.settings.active_game_dir());
        state_.push_toast("Game settings reset", "Cleared for both versions");
        break;
    case Hit::ResetAssets:
        clear_dir(state_.settings.active_assets_dir());
        state_.push_toast("Assets cleared", "Will re-download on launch");
        break;
    case Hit::ResetDownloads:
        clear_dir(paths::downloads_dir());
        clear_dir(paths::libraries_dir());
        clear_dir(paths::versions_dir());
        state_.push_toast("Downloads cleared", "Will re-download on launch");
        break;
    case Hit::ResetJre:
        clear_dir(state_.settings.active_java_dir());
        state_.push_toast("JRE cleared", "Java 8 will re-download on launch");
        break;
    case Hit::ResetLauncherCfg:
        state_.settings.reset_launcher();
        apply_settings();
        state_.push_toast("Launcher reset", "Launcher settings restored");
        break;
    case Hit::ResetAll:
        if (confirm_reset(Hit::ResetAll)) {
            clear_dir(paths::data_root());
            state_.settings = Settings();
            state_.settings.save();
            apply_settings();
            state_.servers.clear();
            state_.scroll_servers = 0.0f;
            state_.accounts = {};
            state_.push_toast("All data reset", "%APPDATA%\\Com-Client recreated");
        }
        break;
    case Hit::ResetGameDir:
        if (confirm_reset(Hit::ResetGameDir)) {
            clear_dir(paths::game_dir());
            state_.push_toast("Game directory reset", "Cleared %APPDATA%\\Com-Client\\game");
        }
        break;
    case Hit::ResetLauncherFull:
        if (confirm_reset(Hit::ResetLauncherFull)) {
            state_.settings = Settings();
            state_.settings.save();
            apply_settings();
            state_.push_toast("Launcher reset", "Settings restored to default");
        }
        break;
    default:
        break;
    }
}

void App::click_about(Hit hit) {
    switch (hit.kind) {
    case Hit::AboutSupport:
    case Hit::AboutDiscord:
        open_target(version::DISCORD_INVITE_URL);
        break;
    case Hit::AboutDocs:
    case Hit::AboutFaq:
    case Hit::AboutGithub:
        open_target(version::REPO_URL);
        break;
    case Hit::AboutLogsDir:
        open_dir(files::join(state_.settings.active_game_dir(), "logs"));
        break;
    case Hit::AboutLogsLatest: {
        std::string latest = files::join(state_.settings.active_game_dir(), "logs\\latest.log");
        if (files::exists(latest)) {
            open_target(latest);
        } else {
            state_.push_toast("No logs yet", "Launch Minecraft to generate latest.log");
        }
        break;
    }
    default:
        break;
    }
}