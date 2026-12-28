#pragma once

#include "shared/text.h"

namespace gdi {

void fill(HDC dc, const RECT& rc, COLORREF color);
void hline(HDC dc, int x0, int x1, int y, COLORREF color);
void frame(HDC dc, const RECT& rc, COLORREF color);
void draw_text(HDC dc, HFONT font, COLORREF color, RECT rc, std::string_view s, UINT flags);
void draw_bitmap(HDC dc, int x, int y, int w, int h, HBITMAP bmp);
void blit_bgra_premul(HDC dc, int x, int y, int w, int h, const Bytes& bgra, COLORREF background);
void blend_bgra_premul(uint8_t* dst, const uint8_t* src);
HBITMAP make_dib(int w, int h, uint8_t** bits);

class BufferedPaint {
public:
    explicit BufferedPaint(HWND hwnd);
    BufferedPaint(const BufferedPaint&) = delete;
    BufferedPaint& operator=(const BufferedPaint&) = delete;
    ~BufferedPaint();

    HDC dc() const { return dc_; }
    const RECT& client() const { return client_; }

private:
    HWND hwnd_;
    PAINTSTRUCT ps_;
    RECT client_{};
    HDC target_;
    HDC dc_;
    HBITMAP bmp_;
    HGDIOBJ old_;
};

}