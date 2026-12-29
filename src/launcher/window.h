#pragma once

uint32_t window_dpi(HWND hwnd);
int scale_px(int v, uint32_t dpi);
void sync_menu_theme();
void show_window(HWND hwnd);
std::optional<std::string> pick_folder(HWND owner, const std::string& start);
void open_target(const std::string& target);
void copy_clipboard(HWND hwnd, const std::string& text);
std::string read_clipboard(HWND hwnd);