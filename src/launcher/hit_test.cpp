#include "launcher/hit_test.h"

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

Hit field(TextField field) {
    return Hit(Hit::Field, static_cast<size_t>(field));
}

D2D1_RECT_F grow(D2D1_RECT_F r, float by) {
    return {r.left - by, r.top, r.right + by, r.bottom};
}

}

bool HitTester::over(const D2D1_RECT_F& r) const {
    return inside(x_, y_, r);
}

Hit HitTester::run() const {
    if (state_.toast) {
        ToastLayout toast = at_.toast(*state_.toast);
        if (over(toast.box)) {
            return over(toast.close) ? Hit::ToastClose : Hit::None;
        }
    }
    if (state_.ms_modal_open) {
        return modal();
    }
    if (state_.menu != Menu::None) {
        return menu();
    }
    if (Found hit = top_bar()) {
        return *hit;
    }
    switch (state_.active_tab) {
    case Tab::Home:
        return home().value_or(Hit::DragBar);
    case Tab::Servers:
        return servers().value_or(Hit::DragBar);
    default:
        return settings().value_or(Hit::DragBar);
    }
}

Hit HitTester::modal() const {
    ModalLayout m = at_.modal();
    if (over(m.close)) {
        return Hit::ModalClose;
    }
    if (!state_.ms_error.empty()) {
        if (over(m.retry)) {
            return Hit::ModalRetry;
        }
    } else if (!state_.ms_code.empty()) {
        if (over(m.copy)) {
            return Hit::ModalCopyCode;
        }
        if (over(m.link)) {
            return Hit::ModalOpenLink;
        }
    }
    return over(m.box) ? Hit::None : Hit::ModalClose;
}

Hit HitTester::menu() const {
    if (!over(at_.menu())) {
        return top_bar().value_or(Hit::MenuClose);
    }
    bool accounts = state_.menu == Menu::Accounts;
    for (size_t i = 0; i < at_.menu_count(); ++i) {
        if (accounts && over(at_.account_remove(i))) {
            return Hit(Hit::AccountsRemove, i);
        }
        if (over(at_.menu_row(i))) {
            return Hit(accounts ? Hit::AccountsSelect : state_.menu == Menu::Presets ? Hit::SetPresetItem : Hit::VersionItem, i);
        }
    }
    return accounts && over(at_.account_add()) ? Hit::AccountsAddMs : Hit::None;
}

HitTester::Found HitTester::top_bar() const {
    return first_hit(x_, y_, {
        {at_.close(), Hit::Close},
        {at_.minimize(), Hit::Minimize},
        {at_.account(), Hit::Accounts},
        {grow(at_.tab(0), 15.0f), Hit::TabHome},
        {grow(at_.tab(1), 15.0f), Hit::TabServers},
        {grow(at_.tab(2), 15.0f), Hit::TabSettings},
    });
}

HitTester::Found HitTester::home() const {
    if (Found hit = first_hit(x_, y_, {{at_.launch_arrow(), Hit::LaunchArrow}, {at_.launch_main(), Hit::LaunchMain}})) {
        return hit;
    }
    if (at_.quick_visible()) {
        for (size_t i = 0; i < state_.quick_count(); ++i) {
            if (over(at_.quick(i))) {
                return Hit(Hit::QuickServer, i);
            }
        }
        return std::nullopt;
    }
    StatusLineLayout line = at_.status_line();
    return first_hit(x_, y_, {{line.button, Hit::OpenReport}, {line.box, Hit::None}});
}

HitTester::Found HitTester::servers() const {
    Found hit = first_hit(x_, y_, {
        {at_.server_add(), Hit::SrvAdd},
        {at_.server_refresh(), Hit::SrvRefresh},
        {at_.server_version(), Hit::SrvVersion},
    });
    if (hit || !over(at_.server_view())) {
        return hit;
    }
    if (state_.server_editor) {
        ServerEditorLayout editor = at_.server_editor();
        hit = first_hit(x_, y_, {
            {editor.name, field(TextField::ServerName)},
            {editor.address, field(TextField::ServerAddr)},
            {editor.save, Hit::SrvSave},
            {editor.cancel, Hit::SrvCancel},
            {editor.box, Hit::None},
        });
        if (hit) {
            return hit;
        }
    }
    for (size_t i = 0; i < state_.servers.size(); ++i) {
        ServerRowLayout row = at_.server_row(i);
        hit = first_hit(x_, y_, {{row.remove, Hit(Hit::SrvDelete, i)}, {row.edit, Hit(Hit::SrvEdit, i)}, {row.play, Hit(Hit::SrvPlay, i)}, {row.box, Hit(Hit::SrvRow, i)}});
        if (hit) {
            return hit;
        }
    }
    return std::nullopt;
}

HitTester::Found HitTester::settings() const {
    for (size_t i = 0; i < std::size(SETTINGS_LABELS); ++i) {
        if (over(at_.side_item(i))) {
            return Hit(Hit::SetSub, i);
        }
    }
    bool about_page = state_.settings_sub == SettingsSub::About;
    D2D1_RECT_F advanced = at_.advanced();
    advanced.left = at_.side_item(0).left;
    if (!about_page && over(advanced)) {
        return Hit::SetAdvanced;
    }
    if (over(at_.side())) {
        return Hit::None;
    }
    if (!over(at_.panel())) {
        return std::nullopt;
    }
    if (about_page) {
        return about();
    }
    std::vector<SettingRow> rows = setting_rows(state_);
    for (size_t i = 0; i < rows.size(); ++i) {
        if (over(at_.setting_row(i))) {
            return setting(i, rows[i]);
        }
    }
    return Hit::None;
}

HitTester::Found HitTester::setting(size_t index, const SettingRow& row) const {
    using Control = SettingRow::Control;
    Found hit;
    switch (row.control) {
    case Control::Memory: {
        MemoryLayout memory = at_.memory(index);
        hit = first_hit(x_, y_, {{memory.field, field(TextField::RamMb)}, {memory.grab, Hit::SetRamSlider}});
        break;
    }
    case Control::Switch:
        hit = first_hit(x_, y_, {{at_.setting_switch(index), row.hit}});
        break;
    case Control::WindowSize: {
        WindowSizeLayout size = at_.window_size(index);
        hit = first_hit(x_, y_, {{size.width, field(TextField::ResW)}, {size.height, field(TextField::ResH)}, {size.presets, Hit::SetPresetsBtn}});
        break;
    }
    case Control::Input:
        hit = first_hit(x_, y_, {{at_.setting_input(index), field(row.field)}});
        break;
    case Control::Choice: {
        std::vector<D2D1_RECT_F> choices = at_.choices(index, row);
        for (size_t i = 0; i < choices.size(); ++i) {
            if (over(choices[i])) {
                return Hit(row.hit, i);
            }
        }
        break;
    }
    case Control::Folder: {
        FolderLayout folder = at_.folder(index);
        hit = first_hit(x_, y_, {{folder.path, Hit(row.hit, FOLDER_OPEN)}, {folder.reset, Hit(row.hit, FOLDER_RESET)}, {folder.change, Hit(row.hit, FOLDER_CHANGE)}});
        break;
    }
    case Control::Button:
        hit = first_hit(x_, y_, {{at_.setting_button(index, reset_label(state_, row)), row.hit}});
        break;
    }
    return hit.value_or(Hit::None);
}

HitTester::Found HitTester::about() const {
    if (over(at_.about_copy())) {
        return Hit::AboutCopy;
    }
    for (size_t i = 0; i < std::size(ABOUT_LINKS); ++i) {
        if (over(at_.about_link(i))) {
            return Hit(Hit::AboutLink, i);
        }
    }
    return Hit::None;
}