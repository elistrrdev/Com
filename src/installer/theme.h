#pragma once

using AllowDarkFn = bool WINAPI(HWND, bool);

struct Theme {
    bool dark = false;
    COLORREF content = 0;
    COLORREF panel = 0;
    COLORREF text = 0;
    COLORREF subtext = 0;
    COLORREF line = 0;
    COLORREF line_light = 0;
    COLORREF field = 0;
    COLORREF field_text = 0;
    COLORREF accent = 0;
    COLORREF track = 0;
    COLORREF track_border = 0;
    COLORREF box_border = 0;
    COLORREF check = 0;

    static Theme system();
};

AllowDarkFn* init_dark_mode();
void theme_control(HWND hwnd, bool dark, const wchar_t* dark_theme, AllowDarkFn* allow_dark);
void theme_title_bar(HWND hwnd, bool dark);