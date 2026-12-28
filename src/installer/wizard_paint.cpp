#include "installer/gdi.h"
#include "installer/wizard.h"
#include "installer/wizard_layout.h"
#include "shared/colors.h"
#include "shared/image.h"
#include "shared/resource_ids.h"
#include "shared/system.h"
#include "shared/version.h"

HBITMAP Wizard::make_watermark(int w, int h) const {
    uint8_t* bits = nullptr;
    HBITMAP bmp = gdi::make_dib(w, h, &bits);
    if (!bmp) {
        return nullptr;
    }
    HDC dc = CreateCompatibleDC(nullptr);
    HGDIOBJ old = SelectObject(dc, bmp);
    for (int y = 0; y < h; ++y) {
        float t = static_cast<float>(y) / static_cast<float>(h);
        COLORREF row = RGB(static_cast<uint8_t>(14.0f + 18.0f * t), static_cast<uint8_t>(18.0f + 28.0f * t), static_cast<uint8_t>(26.0f + 52.0f * t));
        gdi::hline(dc, 0, w, y, row);
    }
    GdiFlush();

    int icon = w * 2 / 3;
    int icon_x = (w - icon) / 2;
    int icon_y = h / 2 - icon;
    auto logo = decode_png_bgra_sized(load_resource(IDR_LOGO), static_cast<uint32_t>(icon), static_cast<uint32_t>(icon));
    if (logo && bits) {
        for (int y = std::max(0, -icon_y); y < icon && icon_y + y < h; ++y) {
            for (int x = 0; x < icon; ++x) {
                gdi::blend_bgra_premul(bits + ((icon_y + y) * w + icon_x + x) * 4, &(*logo)[static_cast<size_t>((y * icon + x) * 4)]);
            }
        }
    }

    int height = -(h * 9 / 100);
    UINT centered = DT_CENTER | DT_SINGLELINE | DT_VCENTER;
    HFONT name_font = CreateFontW(height, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    gdi::draw_text(dc, name_font, RGB(232, 236, 244), {0, h / 2 + h / 40, w, h / 2 + h / 6}, version::APP_NAME, centered);
    DeleteObject(name_font);
    HFONT version_font = CreateFontW(height / 2, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    gdi::draw_text(dc, version_font, colors::colorref(colors::HIGHLIGHT), {0, h / 2 + h / 6, w, h / 2 + h / 6 + h / 14}, version::APP_VERSION, centered);
    DeleteObject(version_font);
    SelectObject(dc, old);
    DeleteDC(dc);
    return bmp;
}

void Wizard::paint(HDC dc, const RECT& client) const {
    gdi::fill(dc, client, theme_.content);
    if (page_ == Page::Welcome || page_ == Page::Finish) {
        paint_intro(dc, client);
    } else {
        paint_header(dc, client);
        switch (page_) {
        case Page::License:
            paint_license(dc);
            break;
        case Page::Location:
            paint_location(dc);
            break;
        case Page::Options:
            gdi::draw_text(dc, body_font_, theme_.text, box(36, 70, 428, 40), "Select the additional tasks you would like Setup to perform while installing Com, then click Install.", DT_WORDBREAK);
            break;
        case Page::Install:
            paint_install(dc);
            break;
        default:
            break;
        }
    }
    gdi::hline(dc, 0, client.right, px(K_BAND), theme_.line);
    gdi::hline(dc, 0, client.right, px(K_BAND) + 1, theme_.line_light);
}

void Wizard::paint_intro(HDC dc, const RECT& client) const {
    const std::string version = version::APP_VERSION;
    gdi::fill(dc, {0, 0, client.right, px(K_BAND)}, theme_.panel);
    if (watermark_) {
        gdi::draw_bitmap(dc, 0, 0, px(K_WATERMARK), px(K_BAND), watermark_);
    }
    if (page_ == Page::Welcome) {
        gdi::draw_text(dc, title_font_, theme_.text, box(176, 16, 312, 50), "Welcome to Com " + version + " Setup", DT_WORDBREAK);
        gdi::draw_text(
            dc,
            body_font_,
            theme_.text,
            box(176, 70, 312, 250),
            "This wizard will guide you through the installation of Com " + version + ".\r\n\r\n"
            "Com is a Minecraft Java Edition 1.7.10 and 1.8.9 launcher that keeps everything organized in %APPDATA%\\Com-Client.\r\n\r\n"
            "Setup requires an internet connection to fetch the latest license from GitHub.\r\n\r\n"
            "Click Next to continue.",
            DT_WORDBREAK);
    } else {
        gdi::draw_text(dc, title_font_, theme_.text, box(176, 16, 312, 50), "Completing Com " + version + " Setup", DT_WORDBREAK);
        gdi::draw_text(dc, body_font_, theme_.text, box(176, 70, 312, 120), "Com " + version + " has been installed on your computer.\r\n\r\nClick Finish to close Setup.", DT_WORDBREAK);
    }
}

void Wizard::paint_header(HDC dc, const RECT& client) const {
    const std::string version = version::APP_VERSION;
    gdi::fill(dc, {0, 0, client.right, px(K_HEADER)}, theme_.panel);
    gdi::hline(dc, 0, client.right, px(K_HEADER), theme_.line);
    gdi::hline(dc, 0, client.right, px(K_HEADER) + 1, theme_.line_light);

    std::string title;
    std::string sub;
    if (page_ == Page::License) {
        title = "License Agreement";
        sub = "Latest license from GitHub for Com " + version + ".";
    } else if (page_ == Page::Location) {
        title = "Choose Install Location";
        sub = "Choose the folder in which to install Com " + version + ".";
    } else if (page_ == Page::Options) {
        title = "Choose Additional Tasks";
        sub = "Which additional tasks should be performed?";
    } else if (job_.update_mode) {
        title = "Updating";
        sub = "Please wait while Com is updated to " + version + ".";
    } else {
        title = "Installing";
        sub = "Please wait while Com " + version + " is being installed.";
    }
    gdi::draw_text(dc, bold_font_, theme_.text, box(20, 11, 400, 18), title, DT_SINGLELINE);
    gdi::draw_text(dc, body_font_, theme_.subtext, box(34, 30, 390, 18), sub, DT_SINGLELINE | DT_END_ELLIPSIS);
    if (header_bgra_) {
        gdi::blit_bgra_premul(dc, px(K_WIDTH - K_HEADER_LOGO - 8), px(4), header_size_, header_size_, *header_bgra_, theme_.panel);
    }
}

void Wizard::paint_license(HDC dc) const {
    const char* hint = "Press Page Down to see the rest of the agreement.";
    if (license_loading_) {
        hint = "Fetching latest license from GitHub...";
    } else if (!license_ready_) {
        hint = "Could not load the license. Check your internet connection and click Retry.";
    }
    gdi::draw_text(dc, body_font_, theme_.text, box(36, 70, 428, 18), hint, DT_SINGLELINE | DT_END_ELLIPSIS);
    RECT field = box(36, 90, 428, 192);
    gdi::fill(dc, field, theme_.field);
    gdi::frame(dc, field, theme_.track_border);
}

void Wizard::paint_location(HDC dc) const {
    gdi::draw_text(dc, body_font_, theme_.text, box(36, 70, 428, 50), "Setup will install Com in the following folder. To install in a different folder, click Browse and select another folder. Click Next to continue.", DT_WORDBREAK);
    RECT group = box(36, 134, 428, 62);
    gdi::frame(dc, group, theme_.line);

    constexpr std::wstring_view LABEL = L"Destination Folder";
    SIZE size{};
    HGDIOBJ old = SelectObject(dc, body_font_);
    GetTextExtentPoint32W(dc, LABEL.data(), static_cast<int>(LABEL.size()), &size);
    SelectObject(dc, old);
    RECT label{group.left + px(8), group.top - size.cy / 2, group.left + px(8) + size.cx + px(6), group.top + size.cy / 2 + 1};
    gdi::fill(dc, label, theme_.content);
    label.left += px(3);
    gdi::draw_text(dc, body_font_, theme_.text, label, "Destination Folder", DT_SINGLELINE);
    gdi::draw_text(dc, body_font_, theme_.text, box(36, 212, 428, 18), space_required_, DT_SINGLELINE);
    gdi::draw_text(dc, body_font_, theme_.text, box(36, 232, 428, 18), space_available_, DT_SINGLELINE);
}

void Wizard::paint_install(HDC dc) const {
    gdi::draw_text(dc, body_font_, theme_.text, box(36, 70, 428, 18), status_, DT_SINGLELINE | DT_END_ELLIPSIS);
    RECT track = box(36, 92, 428, 16);
    gdi::fill(dc, track, theme_.track);
    gdi::frame(dc, track, theme_.track_border);
    LONG right = track.left + 1 + (track.right - track.left - 2) * progress_ / 100;
    if (right > track.left + 1) {
        gdi::fill(dc, {track.left + 1, track.top + 1, right, track.bottom - 1}, theme_.accent);
    }
}

void Wizard::paint_check(HWND hwnd, HDC dc, const RECT& rc) const {
    POINT origin{rc.left, rc.top};
    MapWindowPoints(hwnd, hwnd_, &origin, 1);
    bool intro = page_ == Page::Welcome || page_ == Page::Finish;
    bool on_panel = origin.y < px(K_BAND) && (intro || origin.y < px(K_HEADER));
    gdi::fill(dc, rc, on_panel ? theme_.panel : theme_.content);

    int size = px(14);
    int top = (rc.bottom - size) / 2;
    RECT mark{0, top, size, top + size};
    if (GetWindowLongPtrW(hwnd, GWLP_USERDATA) & 1) {
        gdi::fill(dc, mark, theme_.accent);
        HPEN pen = CreatePen(PS_SOLID, std::max(px(2), 1), theme_.check);
        HGDIOBJ old_pen = SelectObject(dc, pen);
        MoveToEx(dc, size * 3 / 14, top + size * 7 / 14, nullptr);
        LineTo(dc, size * 6 / 14, top + size * 10 / 14);
        LineTo(dc, size * 11 / 14, top + size * 4 / 14);
        SelectObject(dc, old_pen);
        DeleteObject(pen);
    } else {
        gdi::fill(dc, mark, theme_.field);
        gdi::frame(dc, mark, theme_.box_border);
    }

    wchar_t label[256];
    int len = GetWindowTextW(hwnd, label, 256);
    RECT text_rc{size + px(8), 0, rc.right, rc.bottom};
    HGDIOBJ old_font = SelectObject(dc, body_font_);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, IsWindowEnabled(hwnd) ? theme_.text : theme_.line);
    RECT draw_rc = text_rc;
    DrawTextW(dc, label, len, &draw_rc, DT_SINGLELINE | DT_VCENTER);
    if (keyboard_cues_ && GetFocus() == hwnd) {
        RECT measured = text_rc;
        DrawTextW(dc, label, len, &measured, DT_SINGLELINE | DT_VCENTER | DT_CALCRECT);
        LONG h = measured.bottom - measured.top;
        RECT focus{text_rc.left - 2, (rc.bottom - h) / 2 - 1, measured.right + 2, (rc.bottom + h) / 2 + 1};
        SetTextColor(dc, theme_.text);
        DrawFocusRect(dc, &focus);
    }
    SelectObject(dc, old_font);
}