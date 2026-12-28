#include "launcher/app.h"
#include "launcher/options_sync.h"
#include "launcher/servers.h"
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

bool confirmed(bool& armed) {
    armed = !armed;
    return !armed;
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
        state_.accounts_open = false;
        state_.ms_modal_open = false;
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
        if (DWORD err = servers::write_servers_dat(state_.servers, state_.settings.active_game_dir())) {
            state_.push_toast("Sync failed", files::os_error(err));
        } else {
            state_.push_toast("Synced", "Updated game\\servers.dat");
        }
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
        if (hit.index < state_.servers.size()) {
            state_.servers.erase(state_.servers.begin() + static_cast<ptrdiff_t>(hit.index));
            save_servers(state_.servers);
            state_.push_toast("Server removed", "Updated config\\servers.json");
        }
        break;
    default:
        break;
    }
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
        state_.confirm_reset_all = false;
        state_.confirm_reset_game = false;
        state_.confirm_reset_launcher = false;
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
    case Hit::SetDownloadsDirOpen:
        open_dir(s.downloads_dir);
        break;
    case Hit::SetDownloadsDirReset:
        set(s.downloads_dir, paths::downloads_dir());
        break;
    case Hit::SetJreDirOpen:
        open_dir(s.jre_dir);
        break;
    case Hit::SetJreDirReset:
        set(s.jre_dir, paths::jre_dir());
        break;
    default:
        break;
    }
}

void App::click_reset(Hit hit) {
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
        clear_dir(paths::assets_dir());
        state_.push_toast("Assets cleared", "Will re-download on launch");
        break;
    case Hit::ResetDownloads:
        clear_dir(paths::downloads_dir());
        state_.push_toast("Downloads cleared", "Temp download cache removed");
        break;
    case Hit::ResetJre:
        clear_dir(paths::jre_dir());
        state_.push_toast("JRE cleared", "Java 8 will re-download on launch");
        break;
    case Hit::ResetLauncherCfg:
        state_.settings.reset_launcher();
        state_.push_toast("Launcher reset", "Launcher settings restored");
        break;
    case Hit::ResetAll:
        if (confirmed(state_.confirm_reset_all)) {
            clear_dir(paths::data_root());
            state_.settings = Settings();
            state_.settings.save();
            state_.servers.clear();
            state_.accounts = {};
            state_.push_toast("All data reset", "%APPDATA%\\Com-Client recreated");
        }
        break;
    case Hit::ResetGameDir:
        if (confirmed(state_.confirm_reset_game)) {
            clear_dir(paths::game_dir());
            state_.push_toast("Game directory reset", "Cleared %APPDATA%\\Com-Client\\game");
        }
        break;
    case Hit::ResetLauncherFull:
        if (confirmed(state_.confirm_reset_launcher)) {
            state_.settings = Settings();
            state_.settings.save();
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