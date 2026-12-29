#include "launcher/painter.h"
#include "launcher/qr.h"

namespace {

std::string short_link(std::string_view uri) {
    for (std::string_view prefix : {"https://", "http://", "www."}) {
        if (uri.starts_with(prefix)) {
            uri.remove_prefix(prefix.size());
        }
    }
    return std::string(uri);
}

}

void Painter::draw_menu() {
    popup(at_.menu());
    if (state_.menu == Menu::Accounts) {
        draw_accounts_menu();
        return;
    }
    bool presets = state_.menu == Menu::Presets;
    for (size_t i = 0; i < at_.menu_count(); ++i) {
        D2D1_RECT_F row = at_.menu_row(i);
        bool hover = hovered({presets ? Hit::SetPresetItem : Hit::VersionItem, i});
        bool active = presets ? state_.settings.res_width == RES_PRESETS[i].width && state_.settings.res_height == RES_PRESETS[i].height : state_.settings.selected_version == VERSIONS[i];
        if (hover) {
            fill(row, ITEM_RADIUS, colors::WHITE, colors::HOVER_ALPHA);
        }
        text(presets ? RES_PRESETS[i].label : VERSIONS[i], Font::Text, {row.left + 12.0f, row.top, row.right, row.bottom}, hover ? colors::WHITE : presets || active ? colors::TEXT : colors::SOFT);
        if (active && !presets) {
            icon(Icon::Check, row.right - 20.5f, mid_y(row), 17.0f, colors::PRIMARY, 1.0f, ICON_LINE_BOLD);
        }
    }
}

void Painter::draw_accounts_menu() {
    const auto& accounts = state_.accounts.accounts;
    for (size_t i = 0; i < accounts.size(); ++i) {
        D2D1_RECT_F row = at_.menu_row(i);
        D2D1_RECT_F remove = at_.account_remove(i);
        bool remove_hover = hovered({Hit::AccountsRemove, i});
        bool hover = hovered({Hit::AccountsSelect, i}) || remove_hover;
        if (hover) {
            fill(row, ITEM_RADIUS, colors::WHITE, colors::HOVER_ALPHA);
        }
        uint32_t color = hover ? colors::WHITE : colors::TEXT;
        head(accounts[i].uuid, row.left + 12.0f, row.top + 10.0f, color);
        text(accounts[i].username, Font::Text, {row.left + 46.0f, row.top, remove.left - 6.0f, row.bottom}, color);
        if (state_.removing_account(i)) {
            button(remove, "Remove?", BUTTON_RED, remove_hover);
        } else if (state_.accounts.selected == i && !remove_hover) {
            icon(Icon::Check, row.right - 20.5f, mid_y(row), 17.0f, colors::PRIMARY, 1.0f, ICON_LINE_BOLD);
        } else {
            icon(Icon::Close, row.right - 19.5f, mid_y(row), 15.0f, remove_hover ? colors::WHITE : colors::SOFT);
        }
    }
    D2D1_RECT_F add = at_.account_add();
    split_line(add.left, add.top - 7.0f, width_of(add));
    bool hover = hovered(Hit::AccountsAddMs);
    if (hover) {
        fill(add, ITEM_RADIUS, colors::WHITE, colors::HOVER_ALPHA);
    }
    constexpr uint32_t SQUARES[] = {0xf25022, 0x7fba00, 0x00a4ef, 0xffb900};
    for (int i = 0; i < 4; ++i) {
        float x = add.left + 12.0f + static_cast<float>(i % 2) * 9.5f;
        float y = mid_y(add) - 9.0f + static_cast<float>(i / 2) * 9.5f;
        rt_->FillRectangle(snap(rect(x, y, 8.5f, 8.5f)), brush(SQUARES[i]));
    }
    text("Add Microsoft account", Font::Text, {add.left + 42.0f, add.top, add.right, add.bottom}, hover ? colors::WHITE : colors::TEXT);
}

void Painter::draw_modal_shade() {
    rt_->FillRectangle(rect(0.0f, 0.0f, at_.w(), at_.h()), brush(0x0a0c10, 0.72f));
}

void Painter::draw_modal() {
    ModalLayout m = at_.modal();
    popup(m.box);
    icon_button(Icon::Close, m.close, 16.0f, hovered(Hit::ModalClose) && state_.menu == Menu::None);
    text("Sign in with Microsoft", Font::Modal, m.title, colors::TEXT, ALIGN_CENTER);
    if (!state_.ms_error.empty()) {
        fill(m.qr, RADIUS, colors::FIELD);
        icon(Icon::Close, mid_x(m.qr), mid_y(m.qr), 72.0f, colors::RED, 1.0f, 5.0f);
        text(state_.ms_error, Font::Light, m.error, colors::SOFT, ALIGN_CENTER, true);
        button(m.retry, "Retry", BUTTON_PRIMARY, hovered(Hit::ModalRetry));
        return;
    }
    if (state_.ms_loading || state_.ms_code.empty()) {
        fill(m.qr, RADIUS, colors::FIELD);
        text("Getting a code...", Font::Light, m.qr, colors::SOFT, ALIGN_CENTER);
        return;
    }
    draw_qr(m.qr);
    text(state_.ms_code, Font::Code, m.code, colors::TEXT);
    icon(Icon::Copy, mid_x(m.copy), mid_y(m.copy), 17.0f, hovered(Hit::ModalCopyCode) ? colors::WHITE : colors::SOFT);
    text("Scan the code or enter it on", Font::Light, m.hint, colors::SOFT, ALIGN_CENTER);
    text(short_link(state_.ms_uri), Font::Text, m.link, hovered(Hit::ModalOpenLink) ? colors::HIGHLIGHT_HOVER : colors::HIGHLIGHT, ALIGN_CENTER);
    text(text::pad2(state_.ms_expires_left / 60) + ":" + text::pad2(state_.ms_expires_left % 60) + " left", Font::Small, m.left, colors::DIM, ALIGN_CENTER);
}

void Painter::draw_qr(const D2D1_RECT_F& box) {
    fill(box, RADIUS, colors::WHITE);
    auto code = qr::encode(state_.ms_uri + "?otc=" + state_.ms_code);
    if (!code) {
        return;
    }
    float cell = (width_of(box) - 24.0f) / static_cast<float>(code->size);
    float left = box.left + 12.0f;
    float top = box.top + 12.0f;
    ID2D1SolidColorBrush* ink = brush(colors::FIELD);
    for (int row = 0; row < code->size; ++row) {
        for (int col = 0; col < code->size; ++col) {
            if (code->dark(row, col)) {
                rt_->FillRectangle(snap(rect(left + static_cast<float>(col) * cell, top + static_cast<float>(row) * cell, cell, cell)), ink);
            }
        }
    }
}

void Painter::draw_toast() {
    const ToastState& toast = *state_.toast;
    ToastLayout t = at_.toast(toast);
    popup(t.box);
    if (toast.error) {
        icon(Icon::Info, t.box.left + 24.0f, mid_y(t.box), 18.0f, colors::RED_TEXT, 1.0f, ICON_LINE_BOLD);
    } else {
        icon(Icon::Check, t.box.left + 24.0f, mid_y(t.box), 18.0f, colors::PRIMARY, 1.0f, ICON_LINE_BOLD);
    }
    text(toast.title, Font::Text, t.title, colors::TEXT);
    text(toast.subtitle, Font::Small, t.subtitle, colors::SOFT, ALIGN_LEFT, true);
    icon(Icon::Close, mid_x(t.close), mid_y(t.close), 14.0f, hovered(Hit::ToastClose) ? colors::WHITE : colors::SOFT);
}