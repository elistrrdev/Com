#include "launcher/painter.h"
#include "launcher/qr.h"

void Painter::draw_accounts_menu() {
    const auto& accounts = state_.accounts.accounts;
    float count = static_cast<float>(accounts.size());
    D2D1_RECT_F dr = rect(20.0f, 62.0f, 250.0f, 64.0f + count * 40.0f);
    float dw = dr.right - dr.left;
    fill_rr(rrect(dr.left, dr.top, dw, dr.bottom - dr.top, 10.0f), colors::BG_SURFACE);
    stroke_rr(rrect(dr.left, dr.top, dw, dr.bottom - dr.top, 10.0f), colors::BORDER_STRONG);
    for (size_t i = 0; i < accounts.size(); ++i) {
        const Account& acc = accounts[i];
        float ry = dr.top + 8.0f + static_cast<float>(i) * 40.0f;
        bool active = state_.accounts.selected == i;
        bool hov = hovered({Hit::AccountsSelect, i}) || hovered({Hit::AccountsRemove, i});
        uint32_t accent = active ? colors::HIGHLIGHT : colors::TEXT_PRIMARY;
        fill_rr(rrect(dr.left + 8.0f, ry, dw - 16.0f, 34.0f, 7.0f), active ? colors::SECONDARY : hov ? colors::BG_HOVER : colors::BG_ELEVATED, active ? 0.35f : 1.0f);
        if (!draw_avatar(acc.uuid, dr.left + 17.0f, ry + 8.0f)) {
            icons::draw_user(canvas_, brush(accent), dr.left + 26.0f, ry + 17.0f);
        }
        put_text(acc.username, fmt_.btn_left, rect(dr.left + 44.0f, ry, dw - 84.0f, 34.0f), accent);
        bool armed = state_.remove_account_confirm && state_.remove_account_confirm->index == i;
        uint32_t x_col = armed ? 0xe0525c : hovered({Hit::AccountsRemove, i}) ? colors::TEXT_PRIMARY : colors::TEXT_MUTED;
        icons::draw_close(canvas_, brush(x_col), dr.right - 23.0f, ry + 17.0f, 3.8f);
    }
    float add_y = dr.top + 8.0f + count * 40.0f;
    fill_rr(rrect(dr.left + 8.0f, add_y, dw - 16.0f, 46.0f, 8.0f), hovered(Hit::AccountsAddMs) ? colors::BG_HOVER : colors::BG_ELEVATED);
    icons::draw_ms_logo(canvas_, dr.left + 22.0f, add_y + 14.0f, 18.0f);
    put_text("Add a Microsoft Account", fmt_.btn_left, rect(dr.left + 50.0f, add_y, 184.0f, 46.0f), colors::TEXT_PRIMARY);
}

void Painter::draw_ms_modal() {
    const UiState& s = state_;
    rt_->FillRectangle(rect(0.0f, 0.0f, w_, h_), brush(0x000000, 0.62f));
    float mx = std::round((w_ - 360.0f) * 0.5f);
    float my = std::round((h_ - 410.0f) * 0.5f);
    D2D1_ROUNDED_RECT modal = rrect(mx, my, 360.0f, 410.0f, 14.0f);
    fill_rr(modal, colors::BG_SURFACE);
    stroke_rr(modal, colors::BORDER_STRONG);
    icons::draw_close(canvas_, brush(hovered(Hit::ModalClose) ? colors::TEXT_PRIMARY : colors::TEXT_MUTED), mx + 336.0f, my + 24.0f, 5.0f);
    put_text("Sign in with Microsoft", fmt_.hero, rect(mx + 20.0f, my + 26.0f, 320.0f, 32.0f), colors::TEXT_PRIMARY);

    draw_qr_box(mx, my);

    if (!s.ms_error.empty()) {
        button(mx + 120.0f, my + 240.0f, 120.0f, 34.0f, "Retry", false, hovered(Hit::ModalRetry));
    } else if (!s.ms_code.empty()) {
        CodeGroup g = ms_code_group(dwrite_, fmt_.code.Get(), mx, s.ms_code);
        put_text(s.ms_code, fmt_.code, rect(g.code_x - 16.0f, my + 240.0f, g.code_w + 32.0f, 34.0f), colors::TEXT_PRIMARY);
        icons::draw_copy(canvas_, brush(hovered(Hit::ModalCopyCode) ? colors::HIGHLIGHT : colors::TEXT_MUTED), g.copy_x, my + 250.0f);
    } else {
        put_text("...", fmt_.code, rect(mx + 80.0f, my + 240.0f, 200.0f, 34.0f), colors::TEXT_MUTED);
    }

    if (s.ms_error.empty() && !s.ms_loading) {
        std::string left = "Expires in " + text::pad2(s.ms_expires_left / 60) + ":" + text::pad2(s.ms_expires_left % 60);
        fill_rr(rrect(mx + 122.0f, my + 284.0f, 116.0f, 22.0f, 11.0f), colors::BG_ELEVATED);
        put_text(left, fmt_.small_center, rect(mx + 122.0f, my + 284.0f, 116.0f, 22.0f), colors::TEXT_MUTED);
    }
    put_text(s.ms_uri, fmt_.small_center, rect(mx + 24.0f, my + 318.0f, 312.0f, 22.0f), hovered(Hit::ModalOpenLink) ? 0xc3d5f7 : colors::HIGHLIGHT);
    std::string_view foot = "Scan the QR code or enter the code above in your browser.";
    put_text(s.ms_error.empty() ? foot : s.ms_error, fmt_.body_center, rect(mx + 26.0f, my + 344.0f, 308.0f, 54.0f), colors::TEXT_MUTED);
}

void Painter::draw_qr_box(float mx, float my) {
    D2D1_ROUNDED_RECT box = rrect(mx + 108.0f, my + 74.0f, 144.0f, 144.0f, 10.0f);
    if (!state_.ms_error.empty()) {
        fill_rr(box, colors::BG_ELEVATED);
        stroke_rr(box, 0x7a343d);
        icons::draw_close(canvas_, brush(0xe06c75), mx + 180.0f, my + 138.0f, 16.0f);
        put_text("Sign-in unavailable", fmt_.small_center, rect(mx + 114.0f, my + 178.0f, 132.0f, 22.0f), colors::TEXT_MUTED);
        return;
    }
    if (state_.ms_loading || state_.ms_code.empty()) {
        fill_rr(box, colors::BG_ELEVATED);
        stroke_rr(box, colors::BORDER_STRONG);
        put_text("Requesting code...", fmt_.small_center, rect(mx + 114.0f, my + 134.0f, 132.0f, 24.0f), colors::TEXT_MUTED);
        return;
    }
    fill_rr(box, 0xffffff);
    auto code = qr::encode(state_.ms_uri + "?otc=" + state_.ms_code);
    if (!code) {
        return;
    }
    float cell = 124.0f / static_cast<float>(code->size);
    float ox = mx + 118.0f;
    float oy = my + 84.0f;
    ID2D1SolidColorBrush* ink = brush(0x111318);
    for (int r = 0; r < code->size; ++r) {
        for (int c = 0; c < code->size; ++c) {
            if (code->dark(r, c)) {
                rt_->FillRectangle(rect(ox + static_cast<float>(c) * cell, oy + static_cast<float>(r) * cell, cell + 0.15f, cell + 0.15f), ink);
            }
        }
    }
}

void Painter::draw_toast(const ToastState& toast) {
    D2D1_RECT_F tr = rect(w_ - 310.0f, h_ - 108.0f, 290.0f, 56.0f);
    fill_rr(rrect(tr.left, tr.top, 290.0f, 56.0f, 10.0f), colors::BG_ELEVATED);
    stroke_rr(rrect(tr.left, tr.top, 290.0f, 56.0f, 10.0f), colors::PRIMARY, 0.75f);
    icons::draw_check(canvas_, brush(colors::PRIMARY), tr.left + 22.0f, tr.top + 28.0f, 6.5f);
    put_text(toast.title, fmt_.body_bold, rect(tr.left + 40.0f, tr.top + 8.0f, 218.0f, 22.0f), colors::TEXT_PRIMARY);
    put_text(toast.subtitle, fmt_.small_left, rect(tr.left + 40.0f, tr.top + 28.0f, 218.0f, 20.0f), colors::TEXT_MUTED);
    icons::draw_close(canvas_, brush(colors::TEXT_MUTED), tr.right - 17.0f, tr.top + 17.0f, 4.0f);
}