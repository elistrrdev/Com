#pragma once

#include "launcher/painter.h"
#include "shared/image.h"

class Renderer {
public:
    HRESULT init();
    void draw(HWND hwnd, uint32_t dpi, const UiState& state);
    bool animating() const { return target_ && motion_.running(); }
    const Fonts& fonts() const { return fonts_; }
    void resize(uint32_t w, uint32_t h, uint32_t dpi);
    void discard();
    void set_avatar(const std::string& uuid, const Bytes& bgra);
    Hit hit_test(const UiState& state, float x, float y, float w, float h) const;

private:
    HRESULT ensure_target(HWND hwnd, uint32_t dpi);
    void paint(uint32_t dpi, float w, float h, const UiState& state, double now);
    void rebuild_bitmaps(uint32_t dpi);
    void load_server_icon(const std::string& icon, uint32_t dpi);
    Microsoft::WRL::ComPtr<ID2D1Bitmap> make_bitmap(const uint8_t* bgra, uint32_t w, uint32_t h, float dpi) const;
    Microsoft::WRL::ComPtr<ID2D1Bitmap> make_scaled(const RgbaImage& src, float w, float h) const;

    Microsoft::WRL::ComPtr<ID2D1Factory> d2d_;
    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> hwnd_target_;
    Microsoft::WRL::ComPtr<ID2D1RenderTarget> target_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush_;
    Fonts fonts_;
    IconSet icons_;
    Bitmaps bitmaps_;
    Motion motion_;
    uint32_t bitmap_dpi_ = 0;
    std::optional<RgbaImage> logo_src_;
    std::optional<RgbaImage> wall_src_;
};