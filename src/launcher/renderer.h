#pragma once

#include "launcher/painter.h"
#include "shared/image.h"

class Renderer {
public:
    HRESULT init();
    void draw(HWND hwnd, uint32_t dpi, const UiState& state);
    void resize(uint32_t w, uint32_t h, uint32_t dpi);
    void discard();
    void set_avatar(const std::string& uuid, const Bytes& bgra);
    Hit hit_test(const UiState& state, float x, float y, float w, float h) const;

private:
    HRESULT ensure_target(HWND hwnd, uint32_t dpi);
    void paint(uint32_t dpi, float w, float h, const UiState& state);
    void rebuild_bitmaps(uint32_t dpi);
    void load_server_icon(const std::string& icon, uint32_t dpi);
    ComPtr<ID2D1Bitmap> make_bitmap(const uint8_t* bgra, uint32_t w, uint32_t h, float dpi) const;

    ComPtr<ID2D1Factory> d2d_;
    ComPtr<IDWriteFactory> dwrite_;
    ComPtr<ID2D1HwndRenderTarget> hwnd_target_;
    ComPtr<ID2D1RenderTarget> target_;
    ComPtr<ID2D1SolidColorBrush> brush_;
    TextFormats formats_;
    Bitmaps bitmaps_;
    uint32_t bitmap_dpi_ = 0;
    std::optional<RgbaImage> logo_src_;
    std::optional<RgbaImage> logo_grey_src_;
    std::optional<RgbaImage> wall_src_;
    std::optional<RgbaImage> banner_src_;
};