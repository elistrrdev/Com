#include "launcher/window.h"

#include "shared/files.h"
#include "shared/system.h"
#include "shared/text.h"

uint32_t window_dpi(HWND hwnd) {
    UINT dpi = GetDpiForWindow(hwnd);
    if (dpi >= 96) {
        return dpi;
    }
    HDC dc = GetDC(nullptr);
    int val = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(nullptr, dc);
    return val > 0 ? static_cast<uint32_t>(val) : 96;
}

int scale_px(int v, uint32_t dpi) {
    return static_cast<int>((static_cast<int64_t>(v) * dpi + 48) / 96);
}

void sync_menu_theme() {
    HMODULE ux = load_system_dll(L"uxtheme.dll");
    if (auto set_mode = proc_by_ordinal<int WINAPI(int)>(ux, 135)) {
        set_mode(system_uses_dark_mode() ? 2 : 3);
    }
    if (auto flush = proc_by_ordinal<void WINAPI()>(ux, 136)) {
        flush();
    }
    if (auto refresh = proc_by_ordinal<void WINAPI()>(ux, 104)) {
        refresh();
    }
}

void show_window(HWND hwnd) {
    ShowWindow(hwnd, SW_SHOW);
    ShowWindow(hwnd, SW_RESTORE);
    SetForegroundWindow(hwnd);
}

std::optional<std::string> pick_folder(HWND owner, const std::string& start) {
    using Microsoft::WRL::ComPtr;
    ComPtr<IFileOpenDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
        return std::nullopt;
    }
    dialog->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    ComPtr<IShellItem> item;
    if (files::is_dir(start) && SUCCEEDED(SHCreateItemFromParsingName(wide(start).c_str(), nullptr, IID_PPV_ARGS(&item)))) {
        dialog->SetFolder(item.Get());
    }
    item.Reset();
    wchar_t* path = nullptr;
    if (FAILED(dialog->Show(owner)) || FAILED(dialog->GetResult(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
        return std::nullopt;
    }
    std::string out = narrow(path);
    CoTaskMemFree(path);
    return out;
}

void open_target(const std::string& target) {
    ShellExecuteW(nullptr, L"open", wide(target).c_str(), nullptr, nullptr, SW_SHOW);
}

void copy_clipboard(HWND hwnd, const std::string& text) {
    std::wstring w = wide(text);
    size_t bytes = (w.size() + 1) * sizeof(wchar_t);
    if (!OpenClipboard(hwnd)) {
        return;
    }
    EmptyClipboard();
    if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
        if (void* p = GlobalLock(mem)) {
            memcpy(p, w.c_str(), bytes);
            GlobalUnlock(mem);
            SetClipboardData(CF_UNICODETEXT, mem);
        }
    }
    CloseClipboard();
}

std::string read_clipboard(HWND hwnd) {
    if (!OpenClipboard(hwnd)) {
        return {};
    }
    std::string out;
    if (HANDLE mem = GetClipboardData(CF_UNICODETEXT)) {
        if (auto p = static_cast<const wchar_t*>(GlobalLock(mem))) {
            out = narrow(std::wstring_view(p, wcsnlen(p, 1024)));
            GlobalUnlock(mem);
        }
    }
    CloseClipboard();
    return out;
}