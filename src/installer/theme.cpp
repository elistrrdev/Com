#include "installer/theme.h"

#include "shared/colors.h"
#include "shared/system.h"

Theme Theme::system() {
    Theme t;
    t.dark = system_uses_dark_mode();
    if (t.dark) {
        t.content = RGB(32, 32, 32);
        t.panel = RGB(43, 43, 43);
        t.text = RGB(255, 255, 255);
        t.subtext = RGB(206, 206, 206);
        t.line = RGB(64, 64, 64);
        t.line_light = RGB(64, 64, 64);
        t.field = RGB(25, 25, 25);
        t.field_text = RGB(240, 240, 240);
        t.track = RGB(55, 55, 55);
        t.track_border = RGB(80, 80, 80);
        t.box_border = RGB(170, 170, 170);
    } else {
        t.content = GetSysColor(COLOR_3DFACE);
        t.panel = RGB(255, 255, 255);
        t.text = RGB(0, 0, 0);
        t.subtext = RGB(0, 0, 0);
        t.line = RGB(160, 160, 160);
        t.line_light = RGB(255, 255, 255);
        t.field = RGB(255, 255, 255);
        t.field_text = RGB(0, 0, 0);
        t.track = RGB(230, 230, 230);
        t.track_border = RGB(188, 188, 188);
        t.box_border = RGB(51, 51, 51);
    }
    t.accent = colors::colorref(colors::PRIMARY);
    t.check = RGB(15, 15, 15);
    return t;
}

AllowDarkFn* init_dark_mode() {
    HMODULE ux = load_system_dll(L"uxtheme.dll");
    if (auto set_mode = proc_by_ordinal<int WINAPI(int)>(ux, 135)) {
        set_mode(1);
    }
    if (auto refresh = proc_by_ordinal<void WINAPI()>(ux, 104)) {
        refresh();
    }
    return proc_by_ordinal<AllowDarkFn>(ux, 133);
}

void theme_control(HWND hwnd, bool dark, const wchar_t* dark_theme, AllowDarkFn* allow_dark) {
    if (!hwnd) {
        return;
    }
    if (allow_dark) {
        allow_dark(hwnd, dark);
    }
    SetWindowTheme(hwnd, dark ? dark_theme : L"Explorer", nullptr);
    SendMessageW(hwnd, WM_THEMECHANGED, 0, 0);
}

void theme_title_bar(HWND hwnd, bool dark) {
    BOOL value = dark;
    if (FAILED(DwmSetWindowAttribute(hwnd, 20, &value, sizeof(value)))) {
        DwmSetWindowAttribute(hwnd, 19, &value, sizeof(value));
    }
}