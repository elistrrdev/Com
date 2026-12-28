#include "installer/gdi.h"

namespace gdi {

void fill(HDC dc, const RECT& rc, COLORREF color) {
    HBRUSH brush = CreateSolidBrush(color);
    FillRect(dc, &rc, brush);
    DeleteObject(brush);
}

void hline(HDC dc, int x0, int x1, int y, COLORREF color) {
    fill(dc, {x0, y, x1, y + 1}, color);
}

void frame(HDC dc, const RECT& rc, COLORREF color) {
    hline(dc, rc.left, rc.right, rc.top, color);
    hline(dc, rc.left, rc.right, rc.bottom - 1, color);
    fill(dc, {rc.left, rc.top, rc.left + 1, rc.bottom}, color);
    fill(dc, {rc.right - 1, rc.top, rc.right, rc.bottom}, color);
}

void draw_text(HDC dc, HFONT font, COLORREF color, RECT rc, std::string_view s, UINT flags) {
    std::wstring w = wide(s);
    HGDIOBJ old = SelectObject(dc, font);
    SetTextColor(dc, color);
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, w.c_str(), static_cast<int>(w.size()), &rc, flags | DT_NOPREFIX);
    SelectObject(dc, old);
}

void draw_bitmap(HDC dc, int x, int y, int w, int h, HBITMAP bmp) {
    HDC mem = CreateCompatibleDC(dc);
    HGDIOBJ old = SelectObject(mem, bmp);
    BitBlt(dc, x, y, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteDC(mem);
}

HBITMAP make_dib(int w, int h, uint8_t** bits) {
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* raw = nullptr;
    HDC screen = GetDC(nullptr);
    HBITMAP bmp = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &raw, nullptr, 0);
    ReleaseDC(nullptr, screen);
    *bits = static_cast<uint8_t*>(raw);
    return bmp;
}

void blend_bgra_premul(uint8_t* dst, const uint8_t* src) {
    uint32_t inv = 255u - src[3];
    for (int c = 0; c < 3; ++c) {
        dst[c] = static_cast<uint8_t>(std::min(src[c] + (dst[c] * inv + 127) / 255, 255u));
    }
    dst[3] = 255;
}

void blit_bgra_premul(HDC dc, int x, int y, int w, int h, const Bytes& bgra, COLORREF background) {
    size_t pixels = static_cast<size_t>(w) * static_cast<size_t>(h);
    if (bgra.size() < pixels * 4) {
        return;
    }
    uint8_t* bits = nullptr;
    HBITMAP bmp = make_dib(w, h, &bits);
    if (!bmp || !bits) {
        return;
    }
    for (size_t i = 0; i < pixels; ++i) {
        uint8_t* dst = bits + i * 4;
        dst[0] = GetBValue(background);
        dst[1] = GetGValue(background);
        dst[2] = GetRValue(background);
        blend_bgra_premul(dst, &bgra[i * 4]);
    }
    draw_bitmap(dc, x, y, w, h, bmp);
    DeleteObject(bmp);
}

BufferedPaint::BufferedPaint(HWND hwnd) : hwnd_(hwnd), target_(BeginPaint(hwnd, &ps_)) {
    GetClientRect(hwnd, &client_);
    dc_ = CreateCompatibleDC(target_);
    bmp_ = CreateCompatibleBitmap(target_, client_.right, client_.bottom);
    old_ = SelectObject(dc_, bmp_);
}

BufferedPaint::~BufferedPaint() {
    BitBlt(target_, 0, 0, client_.right, client_.bottom, dc_, 0, 0, SRCCOPY);
    SelectObject(dc_, old_);
    DeleteObject(bmp_);
    DeleteDC(dc_);
    EndPaint(hwnd_, &ps_);
}

}