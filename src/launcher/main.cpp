#include "launcher/app.h"
#include "launcher/icons.h"
#include "launcher/integration.h"
#include "launcher/updater.h"
#include "launcher/window.h"
#include "shared/paths.h"
#include "shared/resource_ids.h"
#include "shared/version.h"

namespace {

constexpr wchar_t WINDOW_CLASS[] = L"ComClientWindow";
constexpr UINT_PTR TIMER_TOAST = 1;
constexpr UINT_PTR TIMER_EVENTS = 2;
constexpr ULONG_PTR COPY_LINK = 1;
constexpr DWORD MAX_LINK_BYTES = 2048;
constexpr uint8_t STARTUP_HIDDEN = 1;

std::unique_ptr<App> app;
bool own_corners = false;

void round_corners(HWND hwnd, int w, int h) {
    int d = scale_px(static_cast<int>(WINDOW_RADIUS) * 2, window_dpi(hwnd));
    SetWindowRgn(hwnd, CreateRoundRectRgn(0, 0, w + 1, h + 1, d, d), TRUE);
}

void on_create(HWND hwnd) {
    DWM_WINDOW_CORNER_PREFERENCE corner = DWMWCP_ROUND;
    own_corners = FAILED(DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof(corner)));
    BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    SetTimer(hwnd, TIMER_TOAST, 1000, nullptr);
    SetTimer(hwnd, TIMER_EVENTS, 100, nullptr);
}

void on_dpi_changed(HWND hwnd, WPARAM wp, LPARAM lp) {
    const RECT& to = *reinterpret_cast<const RECT*>(lp);
    int w = to.right - to.left;
    int h = to.bottom - to.top;
    if (app) {
        app->set_dpi(LOWORD(wp), static_cast<uint32_t>(std::max(w, 1)), static_cast<uint32_t>(std::max(h, 1)));
    }
    SetWindowPos(hwnd, nullptr, to.left, to.top, w, h, SWP_NOZORDER);
    InvalidateRect(hwnd, nullptr, FALSE);
}

bool app_message(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (app->taskbar_created_msg() != 0 && msg == app->taskbar_created_msg()) {
        app->restore_tray();
        return true;
    }
    switch (msg) {
    case WM_TIMER:
        if (wp == TIMER_TOAST) {
            app->tick();
        } else if (wp == TIMER_EVENTS) {
            app->drain_events();
        }
        return true;
    case WM_MOUSEMOVE:
        app->mouse_move(lp);
        return true;
    case WM_MOUSELEAVE:
        app->mouse_leave();
        return true;
    case WM_LBUTTONDOWN:
        app->mouse_down(lp);
        return true;
    case WM_LBUTTONUP:
        app->mouse_up();
        return true;
    case WM_MOUSEWHEEL:
        app->mouse_wheel(static_cast<float>(GET_WHEEL_DELTA_WPARAM(wp)) / 120.0f);
        return true;
    case WM_KEYDOWN:
        return app->key_down(wp);
    case WM_CHAR:
        app->type_char(static_cast<wchar_t>(wp));
        return true;
    case WM_TRAY_ICON:
        if (LOWORD(lp) == WM_RBUTTONUP) {
            app->show_tray_menu();
        } else if (LOWORD(lp) == WM_LBUTTONDBLCLK) {
            show_window(hwnd);
        }
        return true;
    case WM_COPYDATA: {
        const COPYDATASTRUCT& data = *reinterpret_cast<const COPYDATASTRUCT*>(lp);
        if (data.dwData == COPY_LINK && data.lpData && data.cbData <= MAX_LINK_BYTES) {
            app->open_link(std::string(static_cast<const char*>(data.lpData), data.cbData));
        }
        return true;
    }
    case WM_COMMAND:
        app->tray_command(LOWORD(wp));
        return true;
    default:
        return false;
    }
}

LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (app && app_message(hwnd, msg, wp, lp)) {
        return 0;
    }
    switch (msg) {
    case WM_CREATE:
        on_create(hwnd);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        if (app) {
            app->paint();
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_SIZE:
        if (own_corners && wp != SIZE_MINIMIZED) {
            round_corners(hwnd, LOWORD(lp), HIWORD(lp));
        }
        if (app) {
            app->resize(LOWORD(lp), HIWORD(lp));
        }
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_DPICHANGED:
        on_dpi_changed(hwnd, wp, lp);
        return 0;
    case WM_NCHITTEST:
        return HTCLIENT;
    case WM_SETTINGCHANGE:
        sync_menu_theme();
        break;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, TIMER_TOAST);
        KillTimer(hwnd, TIMER_EVENTS);
        app.reset();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

HWND create_main_window(HINSTANCE instance) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = instance;
    wc.hIcon = icon_from_png(IDR_LOGO_BG, static_cast<uint32_t>(std::max(GetSystemMetrics(SM_CXICON), 32)));
    wc.hIconSm = icon_from_png(IDR_LOGO_BG, static_cast<uint32_t>(std::max(GetSystemMetrics(SM_CXSMICON), 16)));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = WINDOW_CLASS;
    RegisterClassExW(&wc);
    return CreateWindowExW(0, WINDOW_CLASS, wide(version::APP_NAME).c_str(), WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, BASE_WIDTH, BASE_HEIGHT, nullptr, nullptr, instance, nullptr);
}

void hand_over(HWND running, const integration::StartArgs& args) {
    DWORD pid = 0;
    GetWindowThreadProcessId(running, &pid);
    AllowSetForegroundWindow(pid);
    if (!args.link.empty()) {
        COPYDATASTRUCT data{COPY_LINK, static_cast<DWORD>(args.link.size()), const_cast<char*>(args.link.data())};
        SendMessageTimeoutW(running, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&data), SMTO_ABORTIFHUNG, 5000, nullptr);
    } else if (!args.system_startup) {
        show_window(running);
    }
}

void run(HINSTANCE instance, const integration::StartArgs& args) {
    paths::ensure_data_layout();
    HWND hwnd = create_main_window(instance);
    if (!hwnd) {
        return;
    }
    uint32_t dpi = window_dpi(hwnd);
    int w = scale_px(BASE_WIDTH, dpi);
    int h = scale_px(BASE_HEIGHT, dpi);
    SetWindowPos(hwnd, nullptr, (GetSystemMetrics(SM_CXSCREEN) - w) / 2, (GetSystemMetrics(SM_CYSCREEN) - h) / 2, w, h, SWP_NOZORDER);
    if (own_corners) {
        round_corners(hwnd, w, h);
    }

    UiState state;
    state.own_corners = own_corners;
    state.settings = Settings::load();
    state.accounts = AccountsStore::read().value_or(AccountsStore());
    state.sysinfo = SysInfo::gather(state.settings.active_java_dir());
    Renderer renderer;
    if (FAILED(renderer.init())) {
        return;
    }
    bool hidden = args.system_startup && state.settings.on_system_startup == STARTUP_HIDDEN;
    integration::register_links();
    if (updater::is_installed_copy()) {
        integration::sync_startup(state.settings);
    }
    app = std::make_unique<App>(hwnd, dpi, std::move(state), std::move(renderer));

    if (!hidden) {
        ShowWindow(hwnd, SW_SHOW);
    }
    if (!args.link.empty()) {
        app->open_link(args.link);
    }
    InvalidateRect(hwnd, nullptr, FALSE);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);

    integration::StartArgs args = integration::parse_command_line();
    std::wstring mutex_name = wide(version::SINGLE_INSTANCE_MUTEX);
    CreateMutexW(nullptr, FALSE, mutex_name.c_str());
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND running = FindWindowW(WINDOW_CLASS, nullptr)) {
            hand_over(running, args);
        }
        return 0;
    }

    if (SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) {
        run(instance, args);
        CoUninitialize();
    }
    ExitProcess(0);
}