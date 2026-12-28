#pragma once

#include "installer/setup.h"
#include "installer/theme.h"
#include "shared/result.h"
#include "shared/text.h"

enum class Page {
    Welcome,
    License,
    Location,
    Options,
    Install,
    Finish,
};

class Wizard {
public:
    Wizard(bool update_mode, uint32_t update_pid);
    Wizard(const Wizard&) = delete;
    Wizard& operator=(const Wizard&) = delete;
    ~Wizard();

    int run();

private:
    static LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK check_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

    bool register_classes() const;
    bool create_window();
    bool filter_key(const MSG& msg);
    LRESULT on_message(UINT msg, WPARAM wp, LPARAM lp);
    void on_create();
    void on_command(int id, UINT code);
    void on_next();
    void on_back();
    void on_cancel();
    void on_license(const Result<std::string>& res);
    void on_status(const std::string& text, int percent);
    void on_done(const std::string& err);

    void create_fonts();
    void create_controls();
    HWND make_control(const wchar_t* cls, const char* label, DWORD style, DWORD ex_style, int id, const RECT& rc) const;
    void apply_theme();
    void show_page(Page page);
    void accept_location();
    void begin_install();
    void close_and_launch(bool launch);
    void fetch_license_async() const;
    void update_space();
    void browse_folder() const;
    std::string path_text() const;

    void paint(HDC dc, const RECT& client) const;
    void paint_intro(HDC dc, const RECT& client) const;
    void paint_header(HDC dc, const RECT& client) const;
    void paint_license(HDC dc) const;
    void paint_location(HDC dc) const;
    void paint_install(HDC dc) const;
    void paint_check(HWND hwnd, HDC dc, const RECT& rc) const;
    HBITMAP make_watermark(int w, int h) const;

    int px(int v) const { return (v * dpi_ + 48) / 96; }
    RECT box(int x, int y, int w, int h) const { return {px(x), px(y), px(x + w), px(y + h)}; }

    HINSTANCE instance_;
    HWND hwnd_ = nullptr;
    int dpi_ = 96;
    Page page_ = Page::Welcome;
    Theme theme_;
    AllowDarkFn* allow_dark_;
    HBRUSH content_brush_ = nullptr;
    HBRUSH field_brush_ = nullptr;
    HFONT body_font_ = nullptr;
    HFONT bold_font_ = nullptr;
    HFONT title_font_ = nullptr;
    HICON icon_ = nullptr;
    HICON icon_small_ = nullptr;
    int header_size_ = 0;
    std::optional<Bytes> header_bgra_;
    HBITMAP watermark_ = nullptr;

    HWND license_edit_ = nullptr;
    HWND accept_check_ = nullptr;
    HWND retry_button_ = nullptr;
    HWND path_edit_ = nullptr;
    HWND browse_button_ = nullptr;
    HWND start_menu_check_ = nullptr;
    HWND desktop_check_ = nullptr;
    HWND details_list_ = nullptr;
    HWND launch_check_ = nullptr;
    HWND back_button_ = nullptr;
    HWND next_button_ = nullptr;
    HWND cancel_button_ = nullptr;

    InstallJob job_;
    std::string space_required_;
    std::string space_available_;
    std::string status_ = "Preparing...";
    int progress_ = 0;
    bool installing_ = false;
    bool installed_ = false;
    bool failed_ = false;
    bool keyboard_cues_ = false;
    bool license_loading_ = false;
    bool license_ready_ = false;
};