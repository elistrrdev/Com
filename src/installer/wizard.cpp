#include "installer/wizard.h"

#include "installer/gdi.h"
#include "installer/http.h"
#include "installer/wizard_layout.h"
#include "shared/files.h"
#include "shared/image.h"
#include "shared/payload.h"
#include "shared/resource_ids.h"
#include "shared/system.h"
#include "shared/version.h"

using Microsoft::WRL::ComPtr;

namespace {

constexpr int ID_BACK = 100;
constexpr int ID_NEXT = 101;
constexpr int ID_CANCEL = IDCANCEL;
constexpr int ID_LICENSE = 110;
constexpr int ID_ACCEPT = 111;
constexpr int ID_PATH = 112;
constexpr int ID_BROWSE = 113;
constexpr int ID_STARTMENU = 114;
constexpr int ID_DESKTOP = 115;
constexpr int ID_DETAILS = 116;
constexpr int ID_LAUNCH = 117;
constexpr int ID_RETRY = 118;
constexpr UINT_PTR ID_UPDATE_TIMER = 119;

constexpr UINT WM_INSTALL_STATUS = WM_APP + 1;
constexpr UINT WM_INSTALL_DONE = WM_APP + 2;
constexpr UINT WM_LICENSE_DONE = WM_APP + 3;

constexpr wchar_t WINDOW_CLASS[] = L"ComSetupWindow";
constexpr wchar_t CHECK_CLASS[] = L"ComSetupCheck";

Wizard* wizard = nullptr;

template <class T>
void post_value(HWND hwnd, UINT msg, WPARAM wp, T value) {
    auto box = std::make_unique<T>(std::move(value));
    if (PostMessageW(hwnd, msg, wp, reinterpret_cast<LPARAM>(box.get()))) {
        box.release();
    }
}

template <class T>
std::unique_ptr<T> take_value(LPARAM lp) {
    return std::unique_ptr<T>(reinterpret_cast<T*>(lp));
}

int system_dpi() {
    HDC dc = GetDC(nullptr);
    int v = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(nullptr, dc);
    return v > 0 ? v : 96;
}

bool is_checked(HWND hwnd) {
    return SendMessageW(hwnd, BM_GETCHECK, 0, 0) == BST_CHECKED;
}

std::string format_bytes(uint64_t bytes) {
    constexpr double KIB = 1024.0;
    double v = static_cast<double>(bytes);
    if (bytes >= 1024ull * 1024 * 1024) {
        return text::fixed(v / (KIB * KIB * KIB), 2) + " GB";
    }
    if (bytes >= 1024ull * 1024) {
        return text::fixed(v / (KIB * KIB), 1) + " MB";
    }
    return std::to_string(bytes / 1024) + " KB";
}

HICON load_icon(HINSTANCE instance, int id, int cx, int cy) {
    return static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(id), IMAGE_ICON, GetSystemMetrics(cx), GetSystemMetrics(cy), LR_DEFAULTCOLOR));
}

void replace_brush(HBRUSH& brush, COLORREF color) {
    if (brush) {
        DeleteObject(brush);
    }
    brush = CreateSolidBrush(color);
}

bool valid_location(const std::string& dir) {
    return dir.size() >= 3 && files::is_absolute(dir) && dir.find_first_of("*?\"<>|") == std::string::npos && files::parent(dir);
}

}

Wizard::Wizard(bool update_mode, uint32_t update_pid)
    : instance_(GetModuleHandleW(nullptr)), dpi_(system_dpi()), allow_dark_(init_dark_mode()) {
    job_.dir = default_install_dir();
    job_.update_mode = update_mode;
    job_.update_pid = update_pid;
    create_fonts();
    icon_ = load_icon(instance_, IDI_LOGO, SM_CXICON, SM_CYICON);
    icon_small_ = load_icon(instance_, IDI_COM, SM_CXSMICON, SM_CYSMICON);
    header_size_ = px(K_HEADER_LOGO);
    uint32_t logo_px = static_cast<uint32_t>(header_size_);
    header_bgra_ = decode_png_bgra_sized(load_resource(IDR_LOGO_BG), logo_px, logo_px);
    watermark_ = make_watermark(px(K_WATERMARK), px(K_BAND));
    apply_theme();
    wizard = this;
}

Wizard::~Wizard() {
    wizard = nullptr;
    for (HGDIOBJ obj : {HGDIOBJ(watermark_), HGDIOBJ(body_font_), HGDIOBJ(bold_font_), HGDIOBJ(title_font_), HGDIOBJ(content_brush_), HGDIOBJ(field_brush_)}) {
        DeleteObject(obj);
    }
}

void Wizard::create_fonts() {
    NONCLIENTMETRICSW ncm{};
    ncm.cbSize = sizeof(ncm);
    SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, ncm.cbSize, &ncm, 0);
    LOGFONTW lf = ncm.lfMessageFont;
    body_font_ = CreateFontIndirectW(&lf);
    lf.lfWeight = FW_BOLD;
    bold_font_ = CreateFontIndirectW(&lf);
    title_font_ = CreateFontW(-(12 * dpi_ / 72), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, lf.lfFaceName);
}

void Wizard::apply_theme() {
    theme_ = Theme::system();
    replace_brush(content_brush_, theme_.content);
    replace_brush(field_brush_, theme_.field);
    if (!hwnd_) {
        return;
    }
    if (allow_dark_) {
        allow_dark_(hwnd_, theme_.dark);
    }
    theme_title_bar(hwnd_, theme_.dark);
    theme_control(license_edit_, theme_.dark, L"DarkMode_Explorer", allow_dark_);
    theme_control(path_edit_, theme_.dark, L"DarkMode_CFD", allow_dark_);
    for (HWND control : {details_list_, browse_button_, retry_button_, back_button_, next_button_, cancel_button_}) {
        theme_control(control, theme_.dark, L"DarkMode_Explorer", allow_dark_);
    }
    RedrawWindow(hwnd_, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN | RDW_UPDATENOW);
}

bool Wizard::register_classes() const {
    WNDCLASSEXW check{};
    check.cbSize = sizeof(check);
    check.style = CS_HREDRAW | CS_VREDRAW;
    check.lpfnWndProc = check_proc;
    check.hInstance = instance_;
    check.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    check.lpszClassName = CHECK_CLASS;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = window_proc;
    wc.hInstance = instance_;
    wc.hIcon = icon_;
    wc.hIconSm = icon_small_;
    wc.hCursor = check.hCursor;
    wc.lpszClassName = WINDOW_CLASS;
    return RegisterClassExW(&check) && RegisterClassExW(&wc);
}

bool Wizard::create_window() {
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    DWORD ex_style = WS_EX_CONTROLPARENT;
    RECT rc{0, 0, px(K_WIDTH), px(K_HEIGHT)};
    AdjustWindowRectEx(&rc, style, FALSE, ex_style);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int x = work.left + (work.right - work.left - w) / 2;
    int y = work.top + (work.bottom - work.top - h) / 2;
    HWND hwnd = CreateWindowExW(ex_style, WINDOW_CLASS, wide(TITLE).c_str(), style, x, y, w, h, nullptr, nullptr, instance_, nullptr);
    if (!hwnd) {
        return false;
    }
    SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(icon_));
    SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(icon_small_));
    ShowWindow(hwnd, SW_SHOWNORMAL);
    UpdateWindow(hwnd);
    return true;
}

int Wizard::run() {
    if (!register_classes() || !create_window()) {
        return 1;
    }
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!filter_key(msg) && !IsDialogMessageW(hwnd_, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    return installed_ ? 0 : 1;
}

bool Wizard::filter_key(const MSG& msg) {
    if (msg.message != WM_KEYDOWN) {
        return false;
    }
    switch (msg.wParam) {
    case VK_TAB:
    case VK_LEFT:
    case VK_RIGHT:
    case VK_UP:
    case VK_DOWN:
        keyboard_cues_ = true;
        return false;
    case VK_NEXT:
    case VK_PRIOR:
        if (page_ != Page::License || GetFocus() == license_edit_) {
            return false;
        }
        SendMessageW(license_edit_, EM_SCROLL, msg.wParam == VK_NEXT ? SB_PAGEDOWN : SB_PAGEUP, 0);
        return true;
    default:
        return false;
    }
}

HWND Wizard::make_control(const wchar_t* cls, const char* label, DWORD style, DWORD ex_style, int id, const RECT& rc) const {
    HMENU menu = reinterpret_cast<HMENU>(static_cast<INT_PTR>(id));
    HWND ctrl = CreateWindowExW(ex_style, cls, wide(label).c_str(), WS_CHILD | style, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top, hwnd_, menu, instance_, nullptr);
    SendMessageW(ctrl, WM_SETFONT, reinterpret_cast<WPARAM>(body_font_), TRUE);
    return ctrl;
}

void Wizard::create_controls() {
    RECT license_rc = box(36, 90, 428, 192);
    InflateRect(&license_rc, -1, -1);
    license_edit_ = make_control(L"EDIT", "Loading latest license from GitHub...", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL | WS_TABSTOP, 0, ID_LICENSE, license_rc);
    SendMessageW(license_edit_, EM_SETLIMITTEXT, 0, 0);
    RECT inner{};
    GetClientRect(license_edit_, &inner);
    inner.left += px(6);
    inner.top += px(4);
    inner.right -= px(4);
    SendMessageW(license_edit_, EM_SETRECTNP, 0, reinterpret_cast<LPARAM>(&inner));
    accept_check_ = make_control(CHECK_CLASS, "I accept the terms of the License Agreement", WS_TABSTOP, 0, ID_ACCEPT, box(36, 292, 336, 22));
    retry_button_ = make_control(L"BUTTON", "&Retry", BS_PUSHBUTTON | WS_TABSTOP, 0, ID_RETRY, box(382, 290, 82, 25));

    path_edit_ = make_control(L"EDIT", "", ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, ID_PATH, box(50, 154, 310, 24));
    browse_button_ = make_control(L"BUTTON", "B&rowse...", BS_PUSHBUTTON | WS_TABSTOP, 0, ID_BROWSE, box(370, 153, 82, 26));

    start_menu_check_ = make_control(CHECK_CLASS, "Create a Start Menu shortcut", WS_TABSTOP, 0, ID_STARTMENU, box(48, 116, 400, 22));
    desktop_check_ = make_control(CHECK_CLASS, "Create a Desktop shortcut", WS_TABSTOP, 0, ID_DESKTOP, box(48, 142, 400, 22));

    details_list_ = make_control(L"LISTBOX", "", LBS_NOINTEGRALHEIGHT | LBS_NOSEL | WS_VSCROLL, WS_EX_CLIENTEDGE, ID_DETAILS, box(36, 118, 428, 206));

    std::string launch_label = std::string("Launch Com ") + version::APP_VERSION;
    launch_check_ = make_control(CHECK_CLASS, launch_label.c_str(), WS_TABSTOP, 0, ID_LAUNCH, box(176, 200, 300, 22));
    for (HWND check : {start_menu_check_, desktop_check_, launch_check_}) {
        SendMessageW(check, BM_SETCHECK, BST_CHECKED, 0);
    }

    back_button_ = make_control(L"BUTTON", "< &Back", BS_PUSHBUTTON | WS_TABSTOP | WS_VISIBLE, 0, ID_BACK, box(257, 351, 75, 23));
    next_button_ = make_control(L"BUTTON", "&Next >", BS_DEFPUSHBUTTON | WS_TABSTOP | WS_VISIBLE, 0, ID_NEXT, box(332, 351, 75, 23));
    cancel_button_ = make_control(L"BUTTON", "Cancel", BS_PUSHBUTTON | WS_TABSTOP | WS_VISIBLE, 0, ID_CANCEL, box(414, 351, 75, 23));

    SetWindowTextW(path_edit_, wide(default_install_dir()).c_str());
    update_space();
}

void Wizard::show_page(Page page) {
    page_ = page;
    auto show = [](HWND h, bool visible) { ShowWindow(h, visible ? SW_SHOW : SW_HIDE); };
    show(license_edit_, page == Page::License);
    show(accept_check_, page == Page::License);
    show(retry_button_, page == Page::License && !license_loading_ && !license_ready_);
    show(path_edit_, page == Page::Location);
    show(browse_button_, page == Page::Location);
    show(start_menu_check_, page == Page::Options);
    show(desktop_check_, page == Page::Options);
    show(details_list_, page == Page::Install);
    show(launch_check_, page == Page::Finish);

    bool next_enabled = page == Page::License ? license_ready_ && is_checked(accept_check_) : page != Page::Install;
    EnableWindow(back_button_, page == Page::License || page == Page::Location || page == Page::Options);
    EnableWindow(accept_check_, license_ready_);
    EnableWindow(next_button_, next_enabled);
    EnableWindow(cancel_button_, page != Page::Install && page != Page::Finish);
    SetWindowTextW(next_button_, page == Page::Options ? L"&Install" : page == Page::Finish ? L"&Finish" : L"&Next >");
    SetWindowTextW(cancel_button_, L"Cancel");
    RedrawWindow(hwnd_, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

std::string Wizard::path_text() const {
    wchar_t buf[520];
    int n = GetWindowTextW(path_edit_, buf, 520);
    return narrow(std::wstring_view(buf, static_cast<size_t>(n)));
}

void Wizard::update_space() {
    space_required_ = "Space required: " + format_bytes(static_cast<uint64_t>(payload::unpacked_size(load_resource(IDR_PAYLOAD))) * 2);
    space_available_ = "Space available: unknown";
    std::optional<std::string> probe = path_text();
    while (probe) {
        ULARGE_INTEGER free{};
        if (GetDiskFreeSpaceExW(wide(*probe).c_str(), nullptr, nullptr, &free)) {
            space_available_ = "Space available: " + format_bytes(free.QuadPart);
            break;
        }
        probe = files::parent(*probe);
    }
    RECT rc = box(36, 210, 428, 44);
    InvalidateRect(hwnd_, &rc, FALSE);
}

void Wizard::browse_folder() const {
    ComPtr<IFileOpenDialog> picker;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&picker)))) {
        return;
    }
    FILEOPENDIALOGOPTIONS opts = 0;
    if (SUCCEEDED(picker->GetOptions(&opts))) {
        picker->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    }
    picker->SetTitle(L"Select the folder to install Com in");
    ComPtr<IShellItem> item;
    PWSTR raw = nullptr;
    if (FAILED(picker->Show(hwnd_)) || FAILED(picker->GetResult(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &raw))) {
        return;
    }
    std::string chosen = narrow(raw);
    CoTaskMemFree(raw);
    while (chosen.ends_with('\\')) {
        chosen.pop_back();
    }
    if (!text::iequals(files::file_name(chosen), version::INSTALL_DIR_NAME)) {
        chosen += std::string("\\") + version::INSTALL_DIR_NAME;
    }
    SetWindowTextW(path_edit_, wide(chosen).c_str());
}

void Wizard::fetch_license_async() const {
    std::thread([hwnd = hwnd_] { post_value(hwnd, WM_LICENSE_DONE, 0, fetch_license()); }).detach();
}

void Wizard::begin_install() {
    installing_ = true;
    progress_ = 0;
    status_ = "Preparing...";
    show_page(Page::Install);
    std::thread([hwnd = hwnd_, job = job_] {
        HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        std::string err = run_install(job, hwnd, [hwnd](const std::string& text, int percent) { post_value(hwnd, WM_INSTALL_STATUS, static_cast<WPARAM>(percent), text); });
        post_value(hwnd, WM_INSTALL_DONE, 0, std::move(err));
        if (SUCCEEDED(com)) {
            CoUninitialize();
        }
    }).detach();
}

void Wizard::accept_location() {
    std::string dir = path_text();
    dir.erase(dir.find_last_not_of("\\ ") + 1);
    if (!valid_location(dir)) {
        message_box(hwnd_, "Please choose a valid folder to install Com in.", TITLE, MB_OK | MB_ICONWARNING);
        return;
    }
    job_.dir = dir;
    show_page(Page::Options);
}

void Wizard::close_and_launch(bool launch) {
    std::string dir = job_.dir;
    DestroyWindow(hwnd_);
    if (launch) {
        launch_com(dir);
    }
}

void Wizard::on_next() {
    if (!IsWindowEnabled(next_button_)) {
        return;
    }
    switch (page_) {
    case Page::Welcome:
        show_page(Page::License);
        break;
    case Page::License:
        if (license_ready_ && is_checked(accept_check_)) {
            show_page(Page::Location);
        }
        break;
    case Page::Location:
        accept_location();
        break;
    case Page::Options:
        job_.start_menu = is_checked(start_menu_check_);
        job_.desktop = is_checked(desktop_check_);
        begin_install();
        break;
    case Page::Finish:
        close_and_launch(is_checked(launch_check_));
        break;
    default:
        break;
    }
}

void Wizard::on_back() {
    switch (page_) {
    case Page::License:
        show_page(Page::Welcome);
        break;
    case Page::Location:
        show_page(Page::License);
        break;
    case Page::Options:
        show_page(Page::Location);
        break;
    default:
        break;
    }
}

void Wizard::on_cancel() {
    if (installing_) {
        return;
    }
    if (page_ == Page::Finish) {
        close_and_launch(is_checked(launch_check_));
    } else if (failed_ || message_box(hwnd_, "Are you sure you want to quit Com Setup?", TITLE, MB_YESNO | MB_ICONQUESTION) == IDYES) {
        close_and_launch(job_.update_mode && files::exists(job_.dir + "\\" + version::EXE_NAME));
    }
}

void Wizard::on_command(int id, UINT code) {
    switch (id) {
    case ID_NEXT:
        on_next();
        break;
    case ID_BACK:
        on_back();
        break;
    case ID_CANCEL:
        on_cancel();
        break;
    case ID_ACCEPT:
        if (code == BN_CLICKED) {
            EnableWindow(next_button_, license_ready_ && is_checked(accept_check_));
        }
        break;
    case ID_RETRY:
        if (code == BN_CLICKED) {
            license_loading_ = true;
            license_ready_ = false;
            SetWindowTextW(license_edit_, L"Fetching latest license from GitHub...");
            show_page(Page::License);
            fetch_license_async();
        }
        break;
    case ID_BROWSE:
        if (code == BN_CLICKED) {
            browse_folder();
        }
        break;
    case ID_PATH:
        if (code == EN_CHANGE) {
            update_space();
        }
        break;
    default:
        break;
    }
}

void Wizard::on_create() {
    create_controls();
    apply_theme();
    if (job_.update_mode) {
        job_.start_menu = files::exists(start_menu_shortcut());
        job_.desktop = files::exists(desktop_shortcut());
        begin_install();
    } else {
        license_loading_ = true;
        show_page(Page::Welcome);
        fetch_license_async();
    }
}

void Wizard::on_license(const Result<std::string>& res) {
    license_loading_ = false;
    license_ready_ = static_cast<bool>(res);
    if (res) {
        job_.license_text = *res;
        std::string shown = text::replace_all(text::replace_all(*res, "\r\n", "\n"), "\n", "\r\n");
        SetWindowTextW(license_edit_, wide(shown).c_str());
        SendMessageW(license_edit_, EM_SETSEL, 0, 0);
    } else {
        std::string shown = std::string("Failed to download the latest license from:\r\n") + version::LICENSE_RAW_URL + "\r\n\r\n" + res.error + "\r\n\r\nPlease check your internet connection and click Retry.";
        SetWindowTextW(license_edit_, wide(shown).c_str());
    }
    if (page_ == Page::License) {
        show_page(Page::License);
    }
}

void Wizard::on_status(const std::string& text, int percent) {
    status_ = text;
    progress_ = percent;
    LRESULT idx = SendMessageW(details_list_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(wide(text).c_str()));
    SendMessageW(details_list_, LB_SETTOPINDEX, static_cast<WPARAM>(idx), 0);
    RECT rc = box(36, 66, 428, 46);
    InvalidateRect(hwnd_, &rc, FALSE);
}

void Wizard::on_done(const std::string& err) {
    installing_ = false;
    if (err.empty()) {
        installed_ = true;
        if (job_.update_mode) {
            SetTimer(hwnd_, ID_UPDATE_TIMER, 800, nullptr);
        } else {
            show_page(Page::Finish);
        }
        return;
    }
    failed_ = true;
    status_ = "Installation failed";
    SendMessageW(details_list_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(wide(err).c_str()));
    EnableWindow(cancel_button_, TRUE);
    SetWindowTextW(cancel_button_, L"&Close");
    InvalidateRect(hwnd_, nullptr, FALSE);
    message_box(hwnd_, err, TITLE, MB_OK | MB_ICONERROR);
}

LRESULT CALLBACK Wizard::window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (!wizard) {
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    if (msg == WM_CREATE) {
        wizard->hwnd_ = hwnd;
    }
    return wizard->hwnd_ == hwnd ? wizard->on_message(msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT Wizard::on_message(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE:
        on_create();
        return 0;
    case WM_GETFONT:
        return reinterpret_cast<LRESULT>(body_font_);
    case DM_GETDEFID:
        return MAKELRESULT(ID_NEXT, DC_HASDEFID);
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        gdi::BufferedPaint buffer(hwnd_);
        paint(buffer.dc(), buffer.client());
        return 0;
    }
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
    case WM_CTLCOLORSTATIC:
        SetTextColor(reinterpret_cast<HDC>(wp), theme_.field_text);
        SetBkColor(reinterpret_cast<HDC>(wp), theme_.field);
        return reinterpret_cast<LRESULT>(field_brush_);
    case WM_CTLCOLORBTN:
        return reinterpret_cast<LRESULT>(content_brush_);
    case WM_COMMAND:
        on_command(LOWORD(wp), HIWORD(wp));
        return 0;
    case WM_LICENSE_DONE:
        on_license(*take_value<Result<std::string>>(lp));
        return 0;
    case WM_INSTALL_STATUS:
        on_status(*take_value<std::string>(lp), static_cast<int>(wp));
        return 0;
    case WM_INSTALL_DONE:
        on_done(*take_value<std::string>(lp));
        return 0;
    case WM_TIMER:
        if (wp == ID_UPDATE_TIMER) {
            KillTimer(hwnd_, ID_UPDATE_TIMER);
            close_and_launch(true);
        }
        return 0;
    case WM_SETTINGCHANGE:
    case WM_THEMECHANGED:
    case WM_SYSCOLORCHANGE:
        apply_theme();
        return 0;
    case WM_CLOSE:
        on_cancel();
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(hwnd_, msg, wp, lp);
    }
}

LRESULT CALLBACK Wizard::check_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case BM_GETCHECK:
        return GetWindowLongPtrW(hwnd, GWLP_USERDATA) & 1;
    case BM_SETCHECK:
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, wp == BST_CHECKED);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_GETDLGCODE:
        return DLGC_BUTTON;
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
    case WM_ENABLE:
    case WM_SETTEXT: {
        LRESULT res = DefWindowProcW(hwnd, msg, wp, lp);
        InvalidateRect(hwnd, nullptr, FALSE);
        return res;
    }
    case WM_LBUTTONDOWN:
        SetFocus(hwnd);
        SetCapture(hwnd);
        return 0;
    case WM_LBUTTONUP: {
        ReleaseCapture();
        RECT rc{};
        GetClientRect(hwnd, &rc);
        int x = static_cast<short>(LOWORD(lp));
        int y = static_cast<short>(HIWORD(lp));
        if (x >= rc.left && x <= rc.right && y >= rc.top && y <= rc.bottom && IsWindowEnabled(hwnd)) {
            SendMessageW(hwnd, WM_USER, 0, 0);
        }
        return 0;
    }
    case WM_USER: {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (GetWindowLongPtrW(hwnd, GWLP_USERDATA) & 1) ^ 1);
        InvalidateRect(hwnd, nullptr, FALSE);
        SendMessageW(GetParent(hwnd), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(hwnd), BN_CLICKED), reinterpret_cast<LPARAM>(hwnd));
        return 0;
    }
    case WM_KEYUP:
        if (wp == VK_SPACE && IsWindowEnabled(hwnd)) {
            SendMessageW(hwnd, WM_USER, 0, 0);
        }
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        gdi::BufferedPaint buffer(hwnd);
        if (wizard) {
            wizard->paint_check(hwnd, buffer.dc(), buffer.client());
        }
        return 0;
    }
    default:
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
}