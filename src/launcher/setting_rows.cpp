#include "launcher/setting_rows.h"

#include "launcher/geometry.h"

namespace {

using Control = SettingRow::Control;

SettingRow toggle(const char* title, const char* note, Hit::Kind hit, bool on) {
    SettingRow row{Control::Switch, title, note, hit};
    row.on = on;
    return row;
}

SettingRow choice(const char* title, const char* note, Hit::Kind hit, size_t active, std::vector<const char*> choices) {
    SettingRow row{Control::Choice, title, note, hit};
    row.active = active;
    row.choices = std::move(choices);
    return row;
}

SettingRow input(const char* title, TextField field, const std::string& value, const char* placeholder = "") {
    SettingRow row{Control::Input, title, "", Hit::Field};
    row.field = field;
    row.value = value;
    row.placeholder = placeholder;
    return row;
}

SettingRow folder(const char* title, Hit::Kind hit, const std::string& value) {
    SettingRow row{Control::Folder, title, "", hit};
    row.value = value;
    return row;
}

SettingRow reset(const char* title, const char* note, Hit::Kind hit, bool danger = false) {
    SettingRow row{Control::Button, title, note, hit};
    row.danger = danger;
    return row;
}

std::vector<SettingRow> game_rows(const Settings& s) {
    std::vector<SettingRow> rows = {
        {Control::Memory, "Memory"},
        toggle("Preallocate memory", "Reserves all of it when the game starts.", Hit::SetPrealloc, s.preallocate),
        toggle("Fullscreen", "", Hit::SetFullscreen, s.fullscreen),
        {Control::WindowSize, "Window size"},
    };
    if (s.show_advanced) {
        rows.push_back(input("Java arguments", TextField::JvmArgs, s.jvm_args, "default"));
        rows.push_back(toggle("Intel performance flag", "", Hit::SetIntelFlag, s.intel_perf_flag));
        rows.push_back(choice("When the game has an error", "", Hit::SetGameErr, s.on_game_error, {"Ignore", "Show log"}));
        rows.push_back(choice("When the game crashes", "", Hit::SetGameCrash, s.on_game_crash, {"Show in launcher", "Open report", "Ignore"}));
        rows.push_back(input("Command before launch", TextField::PreLaunch, s.pre_launch_cmd));
        rows.push_back(input("Wrapper command", TextField::Wrapper, s.wrapper_cmd));
        rows.push_back(input("Command after exit", TextField::PostExit, s.post_exit_cmd));
    }
    return rows;
}

std::vector<SettingRow> launcher_rows(const Settings& s) {
    std::vector<SettingRow> rows = {
        choice("When the game starts", "", Hit::SetOnLaunch, s.on_game_launch, {"Keep open", "Minimize", "Hide"}),
        choice("When the game closes", "", Hit::SetOnClose, s.on_game_close, {"Keep state", "Restore", "Close"}),
        choice("Discord status", "Hidden shows only that Com Client is open.", Hit::SetDiscord, s.discord_rpc, {"On", "Hidden", "Off"}),
        toggle("Animations", "", Hit::SetAnimations, s.animations),
        folder("Game folder", Hit::SetGameDir, s.game_dir),
        folder("Downloads folder", Hit::SetDownloadsDir, s.downloads_dir),
    };
    if (s.show_advanced) {
        rows.push_back(choice("Start with Windows", "", Hit::SetStartup, s.on_system_startup, {"Open", "Hidden", "Off"}));
        rows.push_back(choice("Links: launcher window", "When you open a com-client:// link.", Hit::SetDeepBehavior, s.deep_link_behavior, {"Use current", "Keep open", "Minimize", "Hide"}));
        rows.push_back(choice("Links: version", "When the link names no version.", Hit::SetDeepVersion, s.deep_link_version, {"Selected", "Recommended"}));
        rows.push_back(folder("Java folder", Hit::SetJreDir, s.jre_dir));
    }
    return rows;
}

std::vector<SettingRow> reset_rows(const Settings& s) {
    std::vector<SettingRow> rows = {
        reset("Game settings of Com Client", "Memory, window size, commands.", Hit::ResetCfg),
        reset("Minecraft settings", "Controls, video and sound, for both versions.", Hit::ResetGameCfg),
        reset("Assets", "Downloaded again on the next launch.", Hit::ResetAssets),
        reset("Game downloads", "Versions and libraries.", Hit::ResetDownloads),
        reset("Java", "Downloaded again on the next launch.", Hit::ResetJre),
        reset("Launcher settings", "", Hit::ResetLauncherCfg),
    };
    if (s.show_advanced) {
        rows.push_back(reset("Game folder", "Deletes worlds, screenshots and resource packs.", Hit::ResetGameDir, true));
        rows.push_back(reset("All settings", "Game and launcher settings back to default.", Hit::ResetSettings, true));
        rows.push_back(reset("Everything", "Deletes all data of Com Client, also accounts and worlds.", Hit::ResetEverything, true));
    }
    return rows;
}

}

std::vector<SettingRow> setting_rows(const UiState& state) {
    switch (state.settings_sub) {
    case SettingsSub::Game:
        return game_rows(state.settings);
    case SettingsSub::Launcher:
        return launcher_rows(state.settings);
    case SettingsSub::Reset:
        return reset_rows(state.settings);
    default:
        return {};
    }
}

float setting_row_height(SettingsSub sub) {
    return sub == SettingsSub::Reset ? RESET_ROW_H : SETTING_ROW_H;
}

const char* reset_label(const UiState& state, const SettingRow& row) {
    return state.reset_armed(row.hit) ? "Click again" : "Reset";
}