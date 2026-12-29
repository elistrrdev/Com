#include "launcher/hit_test.h"

#include "launcher/geometry.h"

namespace {

struct Area {
    D2D1_RECT_F bounds;
    Hit hit;
};

std::optional<Hit> first_hit(float x, float y, std::initializer_list<Area> areas) {
    for (const Area& area : areas) {
        if (inside(x, y, area.bounds)) {
            return area.hit;
        }
    }
    return std::nullopt;
}

}

bool HitTester::over(float x, float y, float w, float h) const {
    return inside(x_, y_, rect(x, y, w, h));
}

Hit HitTester::run() const {
    D2D1_RECT_F toast = rect(w_ - 310.0f, h_ - 108.0f, 290.0f, 56.0f);
    if (state_.toast && over(toast.right - 28.0f, toast.top + 6.0f, 22.0f, 22.0f)) {
        return Hit::ToastClose;
    }
    if (state_.ms_modal_open) {
        return modal();
    }
    if (state_.accounts_open) {
        if (Found hit = accounts_menu()) {
            return *hit;
        }
    }
    if (state_.presets_open && state_.active_tab == Tab::Settings && state_.settings_sub == SettingsSub::Game) {
        if (Found hit = presets_menu()) {
            return *hit;
        }
    }
    if (Found hit = top_bar()) {
        return *hit;
    }
    Found hit;
    switch (state_.active_tab) {
    case Tab::Home:
        hit = home();
        break;
    case Tab::Servers:
        hit = servers();
        break;
    case Tab::Settings:
        hit = settings();
        break;
    case Tab::About:
        hit = about();
        break;
    }
    if (hit) {
        return *hit;
    }
    if (state_.toast && inside(x_, y_, toast)) {
        return Hit::None;
    }
    return Hit::DragBar;
}

Hit HitTester::modal() const {
    float mx = std::round((w_ - 360.0f) * 0.5f);
    float my = std::round((h_ - 410.0f) * 0.5f);
    if (over(mx + 324.0f, my + 12.0f, 24.0f, 24.0f)) {
        return Hit::ModalClose;
    }
    if (!state_.ms_error.empty()) {
        if (over(mx + 120.0f, my + 240.0f, 120.0f, 34.0f)) {
            return Hit::ModalRetry;
        }
    } else if (!state_.ms_code.empty() && over(code_copy_x_ - 8.0f, my + 240.0f, 28.0f, 32.0f)) {
        return Hit::ModalCopyCode;
    }
    if (over(mx + 50.0f, my + 318.0f, 260.0f, 24.0f)) {
        return Hit::ModalOpenLink;
    }
    return over(mx, my, 360.0f, 410.0f) ? Hit::None : Hit::ModalClose;
}

HitTester::Found HitTester::accounts_menu() const {
    size_t count = state_.accounts.accounts.size();
    float rows = static_cast<float>(count) * 40.0f;
    D2D1_RECT_F dr = rect(20.0f, 62.0f, 250.0f, 64.0f + rows);
    float row_w = dr.right - dr.left - 16.0f;
    for (size_t i = 0; i < count; ++i) {
        float ry = dr.top + 8.0f + static_cast<float>(i) * 40.0f;
        if (over(dr.right - 34.0f, ry + 6.0f, 22.0f, 22.0f)) {
            return Hit(Hit::AccountsRemove, i);
        }
        if (over(dr.left + 8.0f, ry, row_w, 34.0f)) {
            return Hit(Hit::AccountsSelect, i);
        }
    }
    if (over(dr.left + 8.0f, dr.top + 8.0f + rows, row_w, 46.0f)) {
        return Hit::AccountsAddMs;
    }
    if (!over(20.0f, 18.0f, 152.0f, 36.0f) && !inside(x_, y_, dr)) {
        return Hit::ModalClose;
    }
    return std::nullopt;
}

HitTester::Found HitTester::presets_menu() const {
    float px = w_ - 122.0f;
    float py = 232.0f - state_.scroll_settings;
    for (size_t i = 0; i < std::size(RES_PRESETS); ++i) {
        if (over(px, py + static_cast<float>(i) * 28.0f, 102.0f, 28.0f)) {
            return Hit(Hit::SetPresetItem, i);
        }
    }
    return std::nullopt;
}

HitTester::Found HitTester::top_bar() const {
    float acc_w = state_.accounts.active() ? 150.0f : 98.0f;
    float close_x = w_ - 56.0f;
    float min_x = close_x - 44.0f;
    float cx = w_ * 0.5f;
    return first_hit(x_, y_, {
        {rect(20.0f, 18.0f, acc_w, 36.0f), Hit::Accounts},
        {rect(close_x, 18.0f, 36.0f, 36.0f), Hit::Close},
        {rect(min_x, 18.0f, 36.0f, 36.0f), Hit::Minimize},
        {rect(cx - 196.0f, 20.0f, 74.0f, 32.0f), Hit::TabHome},
        {rect(cx - 118.0f, 20.0f, 82.0f, 32.0f), Hit::TabServers},
        {rect(cx + 36.0f, 20.0f, 84.0f, 32.0f), Hit::TabSettings},
        {rect(cx + 124.0f, 20.0f, 74.0f, 32.0f), Hit::TabAbout},
    });
}

HitTester::Found HitTester::home() const {
    float hw = 340.0f;
    float hh = 72.0f;
    float hx = (w_ - hw) * 0.5f;
    float hy = 98.0f;
    float footer_y = h_ - 38.0f;
    return first_hit(x_, y_, {
        {rect(hx + hw - 56.0f, hy, 56.0f, hh), Hit::HeroChevron},
        {rect(hx, hy, hw - 56.0f, hh), Hit::HeroMain},
        {rect(w_ - 64.0f, 212.0f, 44.0f, 44.0f), Hit::GearShortcut},
        {rect(20.0f, 212.0f, w_ - 40.0f, 44.0f), Hit::None},
        {rect(20.0f, 272.0f, w_ - 40.0f, footer_y - 16.0f - 272.0f), Hit::None},
    });
}

HitTester::Found HitTester::servers() const {
    Found hit = first_hit(x_, y_, {
        {rect(w_ - 54.0f, 86.0f, 34.0f, 34.0f), Hit::SrvRefresh},
        {rect(w_ - 158.0f, 86.0f, 96.0f, 34.0f), Hit::SrvAdd},
    });
    if (hit || y_ < SERVERS_TOP || y_ > h_ - FOOTER_H) {
        return hit;
    }
    if (state_.server_editor) {
        D2D1_RECT_F row = server_row_rect(state_.server_editor->index.value_or(0), w_, state_.scroll_servers);
        ServerEditorLayout at = server_editor_layout(row);
        hit = first_hit(x_, y_, {{at.name, Hit::SrvName}, {at.address, Hit::SrvAddress}, {at.save, Hit::SrvSave}, {at.cancel, Hit::SrvCancel}, {row, Hit::None}});
        if (hit) {
            return hit;
        }
    }
    for (size_t i = 0; i < state_.servers.size(); ++i) {
        D2D1_RECT_F row = server_row_rect(state_.server_row(i), w_, state_.scroll_servers);
        if (over(row.right - 42.0f, row.top + 16.0f, 32.0f, 32.0f)) {
            return Hit(Hit::SrvDelete, i);
        }
        if (over(row.right - 78.0f, row.top + 16.0f, 32.0f, 32.0f)) {
            return Hit(Hit::SrvEdit, i);
        }
        if (inside(x_, y_, row)) {
            return Hit(Hit::SrvPlay, i);
        }
    }
    return std::nullopt;
}

HitTester::Found HitTester::settings() const {
    float seg_w = 240.0f;
    float seg_x = w_ - 20.0f - seg_w;
    Found hit = first_hit(x_, y_, {
        {rect(seg_x, 86.0f, 80.0f, 32.0f), Hit::SetSubGame},
        {rect(seg_x + 80.0f, 86.0f, 80.0f, 32.0f), Hit::SetSubLauncher},
        {rect(seg_x + 160.0f, 86.0f, 80.0f, 32.0f), Hit::SetSubReset},
        {rect(seg_x - 134.0f, 88.0f, 122.0f, 28.0f), Hit::SetAdvanced},
    });
    if (hit || y_ < 130.0f || y_ > h_ - 38.0f) {
        return hit;
    }
    switch (state_.settings_sub) {
    case SettingsSub::Game:
        return settings_game();
    case SettingsSub::Launcher:
        return settings_launcher();
    default:
        return settings_reset();
    }
}

HitTester::Found HitTester::settings_game() const {
    float sc = state_.scroll_settings;
    Found hit = first_hit(x_, y_, {
        {rect(154.0f, 146.0f - sc, 108.0f, 22.0f), Hit::SetPrealloc},
        {ram_slider_rect(w_, sc), Hit::SetRamSlider},
        {rect(w_ - 88.0f, 148.0f - sc, 68.0f, 30.0f), Hit::SetRamBox},
        {rect(122.0f, 200.0f - sc, 104.0f, 22.0f), Hit::SetFullscreen},
        {rect(320.0f, 200.0f - sc, 180.0f, 30.0f), Hit::SetResW},
        {rect(522.0f, 200.0f - sc, 180.0f, 30.0f), Hit::SetResH},
        {rect(w_ - 122.0f, 200.0f - sc, 102.0f, 30.0f), Hit::SetPresetsBtn},
    });
    if (hit || !state_.settings.show_advanced) {
        return hit;
    }
    return first_hit(x_, y_, {
        {rect(20.0f, 282.0f - sc, 210.0f, 22.0f), Hit::SetIntelFlag},
        {rect(320.0f, 270.0f - sc, w_ - 340.0f, 32.0f), Hit::SetJvmInput},
        {rect(320.0f, 344.0f - sc, 180.0f, 32.0f), Hit::SetGameErr},
        {rect(320.0f, 412.0f - sc, 180.0f, 32.0f), Hit::SetGameCrash},
        {rect(320.0f, 476.0f - sc, w_ - 340.0f, 30.0f), Hit::SetCmdPre},
        {rect(320.0f, 514.0f - sc, w_ - 340.0f, 30.0f), Hit::SetCmdWrap},
        {rect(320.0f, 552.0f - sc, w_ - 340.0f, 30.0f), Hit::SetCmdPost},
    });
}

HitTester::Found HitTester::choice_row(float y, size_t count, Hit::Kind hit) const {
    float n = static_cast<float>(count);
    float cw = (w_ - 340.0f - (n - 1.0f) * 8.0f) / n;
    for (size_t i = 0; i < count; ++i) {
        if (over(320.0f + static_cast<float>(i) * (cw + 8.0f), y - state_.scroll_settings, cw, 32.0f)) {
            return Hit(hit, i);
        }
    }
    return std::nullopt;
}

HitTester::Found HitTester::settings_launcher() const {
    struct Row {
        float y;
        size_t count;
        Hit::Kind hit;
        bool advanced;
    };
    const Row rows[] = {
        {148.0f, 3, Hit::SetOnLaunch, false},
        {212.0f, 3, Hit::SetOnClose, false},
        {276.0f, 3, Hit::SetDiscord, false},
        {468.0f, 3, Hit::SetStartup, true},
        {532.0f, 4, Hit::SetDeepBehavior, true},
        {596.0f, 2, Hit::SetDeepVersion, true},
    };
    bool advanced = state_.settings.show_advanced;
    for (const Row& row : rows) {
        Found hit = row.advanced && !advanced ? std::nullopt : choice_row(row.y, row.count, row.hit);
        if (hit) {
            return hit;
        }
    }
    float sc = state_.scroll_settings;
    Found hit = first_hit(x_, y_, {
        {rect(320.0f, 340.0f - sc, 310.0f, 30.0f), Hit::SetGameDirOpen},
        {rect(640.0f, 340.0f - sc, 32.0f, 30.0f), Hit::SetGameDirReset},
        {rect(682.0f, 340.0f - sc, 90.0f, 30.0f), Hit::SetGameDirPick},
        {rect(320.0f, 404.0f - sc, 310.0f, 30.0f), Hit::SetDownloadsDirOpen},
        {rect(640.0f, 404.0f - sc, 32.0f, 30.0f), Hit::SetDownloadsDirReset},
        {rect(682.0f, 404.0f - sc, 90.0f, 30.0f), Hit::SetDownloadsDirPick},
    });
    if (hit || !advanced) {
        return hit;
    }
    return first_hit(x_, y_, {
        {rect(320.0f, 660.0f - sc, 310.0f, 30.0f), Hit::SetJreDirOpen},
        {rect(640.0f, 660.0f - sc, 32.0f, 30.0f), Hit::SetJreDirReset},
        {rect(682.0f, 660.0f - sc, 90.0f, 30.0f), Hit::SetJreDirPick},
    });
}

HitTester::Found HitTester::settings_reset() const {
    float bw = (w_ - 340.0f - 16.0f) / 3.0f;
    float x1 = 320.0f + bw + 8.0f;
    float x2 = 320.0f + (bw + 8.0f) * 2.0f;
    Found hit = first_hit(x_, y_, {
        {rect(320.0f, 148.0f, bw, 34.0f), Hit::ResetCfg},
        {rect(x1, 148.0f, bw, 34.0f), Hit::ResetGameCfg},
        {rect(x2, 148.0f, bw, 34.0f), Hit::ResetAssets},
        {rect(320.0f, 212.0f, bw, 34.0f), Hit::ResetDownloads},
        {rect(x1, 212.0f, bw, 34.0f), Hit::ResetJre},
        {rect(x2, 212.0f, bw, 34.0f), Hit::ResetLauncherCfg},
    });
    if (hit || !state_.settings.show_advanced) {
        return hit;
    }
    return first_hit(x_, y_, {
        {rect(320.0f, 286.0f, bw, 34.0f), Hit::ResetAll},
        {rect(x1, 286.0f, bw, 34.0f), Hit::ResetGameDir},
        {rect(x2, 286.0f, bw, 34.0f), Hit::ResetLauncherFull},
    });
}

HitTester::Found HitTester::about() const {
    float left_w = w_ - 320.0f;
    float rx = w_ - 280.0f;
    return first_hit(x_, y_, {
        {rect(rx, 114.0f, 260.0f, 34.0f), Hit::AboutSupport},
        {rect(rx, 156.0f, 126.0f, 34.0f), Hit::AboutDocs},
        {rect(rx + 134.0f, 156.0f, 126.0f, 34.0f), Hit::AboutFaq},
        {rect(rx, 232.0f, 126.0f, 34.0f), Hit::AboutLogsDir},
        {rect(rx + 134.0f, 232.0f, 126.0f, 34.0f), Hit::AboutLogsLatest},
        {rect(rx, 308.0f, 126.0f, 34.0f), Hit::AboutDiscord},
        {rect(rx + 134.0f, 308.0f, 126.0f, 34.0f), Hit::AboutGithub},
        {rect(20.0f, 214.0f, left_w, 66.0f), Hit::None},
        {rect(20.0f, 324.0f, left_w, 178.0f), Hit::None},
    });
}