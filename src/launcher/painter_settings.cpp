#include "launcher/painter.h"

void Painter::draw_settings() {
    put_text("Settings", fmt_.title, rect(20.0f, 82.0f, 200.0f, 38.0f), colors::TEXT_PRIMARY);
    float seg_w = 240.0f;
    float seg_x = w_ - 20.0f - seg_w;
    checkbox(seg_x - 134.0f, 91.0f, "Show advanced", state_.settings.show_advanced, hovered(Hit::SetAdvanced));
    D2D1_ROUNDED_RECT seg_rr = rrect(seg_x, 86.0f, seg_w, 32.0f, 8.0f);
    fill_rr(seg_rr, colors::BG_SURFACE);
    stroke_rr(seg_rr, colors::BORDER_STRONG);
    struct Segment {
        const char* label;
        SettingsSub sub;
        Hit hit;
    };
    const Segment segments[] = {
        {"Game", SettingsSub::Game, Hit::SetSubGame},
        {"Launcher", SettingsSub::Launcher, Hit::SetSubLauncher},
        {"Reset", SettingsSub::Reset, Hit::SetSubReset},
    };
    float sx = seg_x;
    for (const Segment& seg : segments) {
        bool active = state_.settings_sub == seg.sub;
        if (active) {
            fill_rr(rrect(sx + 2.0f, 88.0f, 76.0f, 28.0f, 6.0f), colors::BG_HOVER);
        }
        uint32_t col = active ? colors::TEXT_PRIMARY : hovered(seg.hit) ? 0xd2d7e2 : colors::TEXT_MUTED;
        put_text(seg.label, fmt_.btn, rect(sx, 86.0f, 80.0f, 32.0f), col);
        sx += 80.0f;
    }

    rt_->PushAxisAlignedClip(rect(0.0f, 130.0f, w_, std::max(footer_y_ - 130.0f, 1.0f)), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    switch (state_.settings_sub) {
    case SettingsSub::Game:
        draw_settings_game();
        break;
    case SettingsSub::Launcher:
        draw_settings_launcher();
        break;
    case SettingsSub::Reset:
        draw_settings_reset();
        break;
    }
    rt_->PopAxisAlignedClip();
    draw_scrollbar(state_.scroll_settings, state_.max_scroll_settings());
    if (state_.presets_open && state_.settings_sub == SettingsSub::Game) {
        draw_presets_menu();
    }
}

void Painter::draw_settings_game() {
    const Settings& s = state_.settings;
    float sc = state_.scroll_settings;
    section("RAM Allocation", "How much memory should the game use.", 146.0f - sc, 130.0f, 280.0f);
    checkbox(154.0f, 146.0f - sc, "Preallocate", s.preallocate, hovered(Hit::SetPrealloc));

    D2D1_RECT_F sr = ram_slider_rect(w_, sc);
    float sy = sr.top + (sr.bottom - sr.top) * 0.5f;
    fill_rr(rrect(sr.left, sy - 3.5f, sr.right - sr.left, 7.0f, 3.5f), colors::BG_ELEVATED);
    float max_ram = static_cast<float>(state_.max_ram_mb());
    float frac = std::clamp((static_cast<float>(s.ram_mb) - 512.0f) / (max_ram - 512.0f), 0.0f, 1.0f);
    float knob_x = sr.left + frac * (sr.right - sr.left);
    fill_rr(rrect(sr.left, sy - 3.5f, std::max(knob_x - sr.left, 7.0f), 7.0f, 3.5f), colors::PRIMARY);
    rt_->FillEllipse(D2D1_ELLIPSE{pt(knob_x, sy), 7.5f, 7.5f}, brush(0xffffff));
    input_box(w_ - 88.0f, 148.0f - sc, 68.0f, 30.0f, std::to_string(s.ram_mb), "4096", TextField::RamMb);

    section("Resolution", "What resolution should your game window be?", 200.0f - sc, 100.0f, 280.0f);
    checkbox(122.0f, 200.0f - sc, "Fullscreen", s.fullscreen, hovered(Hit::SetFullscreen));
    input_box(320.0f, 200.0f - sc, 180.0f, 30.0f, std::to_string(s.res_width), "854", TextField::ResW);
    put_text("x", fmt_.small_center, rect(500.0f, 200.0f - sc, 22.0f, 30.0f), colors::TEXT_MUTED);
    input_box(522.0f, 200.0f - sc, 180.0f, 30.0f, std::to_string(s.res_height), "480", TextField::ResH);
    button(w_ - 122.0f, 200.0f - sc, 102.0f, 30.0f, "Presets", state_.presets_open, hovered(Hit::SetPresetsBtn));

    if (s.show_advanced) {
        draw_settings_game_advanced();
    }
}

void Painter::draw_settings_game_advanced() {
    const Settings& s = state_.settings;
    float sc = state_.scroll_settings;
    put_text("JVM Arguments", fmt_.section, rect(20.0f, 260.0f - sc, 200.0f, 22.0f), colors::TEXT_PRIMARY);
    checkbox(20.0f, 282.0f - sc, "Intel Performance Flag", s.intel_perf_flag, hovered(Hit::SetIntelFlag));
    put_text("What arguments should we add upon launch?", fmt_.small_left, rect(20.0f, 304.0f - sc, 280.0f, 20.0f), colors::TEXT_MUTED);
    input_box(320.0f, 270.0f - sc, w_ - 340.0f, 32.0f, s.jvm_args, "default", TextField::JvmArgs);

    section("On Game Error", "Action when your game errors.", 342.0f - sc, 200.0f, 280.0f);
    const char* error_label = s.on_game_error == 0 ? "Ignore Game Error" : "Show Error Log";
    button(320.0f, 344.0f - sc, 180.0f, 32.0f, error_label, false, hovered(Hit::SetGameErr));

    section("On Game Crash", "Action when your game crashes.", 410.0f - sc, 200.0f, 280.0f);
    const char* crash_label = s.on_game_crash == 0 ? "Show Crash Prompt" : s.on_game_crash == 1 ? "Open Crash Report" : "Ignore";
    button(320.0f, 412.0f - sc, 180.0f, 32.0f, crash_label, false, hovered(Hit::SetGameCrash));

    put_text("Custom Commands", fmt_.section, rect(20.0f, 476.0f - sc, 240.0f, 22.0f), colors::TEXT_PRIMARY);
    put_text("Pre-launch, wrapper, and post-exit commands.", fmt_.body, rect(20.0f, 500.0f - sc, 280.0f, 48.0f), colors::TEXT_MUTED);
    input_box(320.0f, 476.0f - sc, w_ - 340.0f, 30.0f, s.pre_launch_cmd, "Pre-launch command", TextField::PreLaunch);
    input_box(320.0f, 514.0f - sc, w_ - 340.0f, 30.0f, s.wrapper_cmd, "Wrapper command", TextField::Wrapper);
    input_box(320.0f, 552.0f - sc, w_ - 340.0f, 30.0f, s.post_exit_cmd, "Post-exit command", TextField::PostExit);
}

void Painter::draw_choice_row(float y, const char* title, const char* desc, std::initializer_list<const char*> labels, uint8_t active, Hit::Kind hit) {
    float sc = state_.scroll_settings;
    section(title, desc, y - sc, 260.0f, 280.0f);
    float count = static_cast<float>(labels.size());
    float cw = (w_ - 340.0f - (count - 1.0f) * 8.0f) / count;
    size_t i = 0;
    for (const char* label : labels) {
        button(320.0f + static_cast<float>(i) * (cw + 8.0f), y + 4.0f - sc, cw, 32.0f, label, active == i, hovered({hit, i}));
        ++i;
    }
}

void Painter::draw_dir_row(float y, const char* title, const char* desc, const std::string& value, Hit open_hit, Hit reset_hit, Hit pick_hit) {
    float sc = state_.scroll_settings;
    section(title, desc, y - sc, 260.0f, 280.0f);
    D2D1_ROUNDED_RECT path_rr = rrect(320.0f, y + 4.0f - sc, 310.0f, 30.0f, 7.0f);
    fill_rr(path_rr, hovered(open_hit) ? colors::BG_HOVER : colors::BG_SURFACE);
    stroke_rr(path_rr, colors::BORDER_STRONG);
    icons::draw_folder(canvas_, brush(colors::TEXT_MUTED), 330.0f, y + 13.0f - sc, 13.0f, 11.0f);
    put_text(value, fmt_.small_left, rect(350.0f, y + 4.0f - sc, 272.0f, 30.0f), colors::TEXT_PRIMARY);
    D2D1_ROUNDED_RECT reset_rr = rrect(640.0f, y + 4.0f - sc, 32.0f, 30.0f, 7.0f);
    fill_rr(reset_rr, hovered(reset_hit) ? colors::BG_HOVER : colors::BG_ELEVATED);
    stroke_rr(reset_rr, colors::BORDER_STRONG);
    icons::draw_refresh(canvas_, brush(colors::TEXT_MUTED), 656.0f, y + 19.0f - sc, 5.8f);
    button(682.0f, y + 4.0f - sc, 90.0f, 30.0f, "Change", false, hovered(pick_hit));
}

void Painter::draw_settings_launcher() {
    const Settings& s = state_.settings;
    draw_choice_row(144.0f, "On Game Launch", "Which action should we do upon launch?", {"Keep Open", "Minimize", "Hide"}, s.on_game_launch, Hit::SetOnLaunch);
    draw_choice_row(208.0f, "On Game Close", "Which action when you close your game?", {"Keep State", "Restore", "Close"}, s.on_game_close, Hit::SetOnClose);
    draw_choice_row(272.0f, "Discord Rich Presence", "Show your Com activity on Discord.", {"Enabled", "Hidden", "Disabled"}, s.discord_rpc, Hit::SetDiscord);
    draw_dir_row(336.0f, "Game Directory", "Isolated Minecraft folder for Com.", s.game_dir, Hit::SetGameDirOpen, Hit::SetGameDirReset, Hit::SetGameDirPick);
    draw_dir_row(400.0f, "Downloads Directory", "Folder for downloaded assets.", s.downloads_dir, Hit::SetDownloadsDirOpen, Hit::SetDownloadsDirReset, Hit::SetDownloadsDirPick);
    if (s.show_advanced) {
        draw_choice_row(464.0f, "On System Startup", "Behavior when your system starts.", {"Focus", "Open Hidden", "Keep Closed"}, s.on_system_startup, Hit::SetStartup);
        draw_choice_row(528.0f, "Deep Link Behavior", "Action on launch from a deep link.", {"Use Current", "Keep Open", "Minimize", "Hide"}, s.deep_link_behavior, Hit::SetDeepBehavior);
        draw_choice_row(592.0f, "Deep Link Version", "Version when link omits one.", {"Use Selected Version", "Use Recommended Version"}, s.deep_link_version, Hit::SetDeepVersion);
        draw_dir_row(656.0f, "JRE Directory", "Managed Java 8 folder.", s.jre_dir, Hit::SetJreDirOpen, Hit::SetJreDirReset, Hit::SetJreDirPick);
    }
}

void Painter::draw_settings_reset() {
    float bw = (w_ - 340.0f - 16.0f) / 3.0f;
    float x1 = 320.0f + bw + 8.0f;
    float x2 = 320.0f + (bw + 8.0f) * 2.0f;
    section("Reset Minecraft", "Reset Minecraft directories.", 144.0f, 260.0f, 260.0f);
    button(320.0f, 148.0f, bw, 34.0f, "Reset Config Settings", false, hovered(Hit::ResetCfg));
    button(x1, 148.0f, bw, 34.0f, "Reset Game Settings", false, hovered(Hit::ResetGameCfg));
    button(x2, 148.0f, bw, 34.0f, "Reset Assets Cache", false, hovered(Hit::ResetAssets));

    section("Reset Launcher", "Reset launcher directories or settings.", 208.0f, 260.0f, 260.0f);
    button(320.0f, 212.0f, bw, 34.0f, "Reset Game Downloads", false, hovered(Hit::ResetDownloads));
    button(x1, 212.0f, bw, 34.0f, "Reset JRE Downloads", false, hovered(Hit::ResetJre));
    button(x2, 212.0f, bw, 34.0f, "Reset Launcher Settings", false, hovered(Hit::ResetLauncherCfg));

    if (state_.settings.show_advanced) {
        auto danger = [&](float x, bool armed, const char* label, Hit hit) { button(x, 286.0f, bw, 34.0f, armed ? "Click to confirm" : label, false, hovered(hit), true); };
        put_text("Reset All", fmt_.section, rect(20.0f, 282.0f, 260.0f, 22.0f), colors::TEXT_PRIMARY);
        put_text("Warning: deletes Minecraft or launcher data. Click twice to confirm.", fmt_.body, rect(20.0f, 306.0f, 280.0f, 48.0f), colors::TEXT_MUTED);
        danger(320.0f, state_.reset_armed(Hit::ResetAll), "Reset All", Hit::ResetAll);
        danger(x1, state_.reset_armed(Hit::ResetGameDir), "Reset Game Directory", Hit::ResetGameDir);
        danger(x2, state_.reset_armed(Hit::ResetLauncherFull), "Reset Launcher", Hit::ResetLauncherFull);
    }
}

void Painter::draw_scrollbar(float scroll, float max_sc) {
    if (max_sc <= 0.0f) {
        return;
    }
    float track_top = 136.0f;
    float track_h = footer_y_ - track_top - 8.0f;
    float thumb_h = std::max(track_h * (track_h / (track_h + max_sc)), 36.0f);
    float frac = std::clamp(scroll / max_sc, 0.0f, 1.0f);
    float thumb_y = track_top + frac * (track_h - thumb_h);
    fill_rr(rrect(w_ - 8.0f, thumb_y, 4.0f, thumb_h, 2.0f), colors::BORDER_STRONG, 0.9f);
}

void Painter::draw_presets_menu() {
    float px = w_ - 122.0f;
    float py = 232.0f - state_.scroll_settings;
    float ph = static_cast<float>(std::size(RES_PRESETS)) * 28.0f;
    fill_rr(rrect(px, py, 102.0f, ph, 7.0f), colors::BG_ELEVATED);
    stroke_rr(rrect(px, py, 102.0f, ph, 7.0f), colors::BORDER_STRONG);
    for (size_t i = 0; i < std::size(RES_PRESETS); ++i) {
        float iy = py + static_cast<float>(i) * 28.0f;
        if (hovered({Hit::SetPresetItem, i})) {
            fill_rr(rrect(px + 2.0f, iy + 2.0f, 98.0f, 24.0f, 5.0f), colors::BG_HOVER);
        }
        put_text(RES_PRESETS[i].label, fmt_.small_center, rect(px, iy, 102.0f, 28.0f), colors::TEXT_PRIMARY);
    }
}