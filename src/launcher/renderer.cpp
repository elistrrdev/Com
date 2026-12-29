#include "launcher/renderer.h"

#include "launcher/hit_test.h"
#include "launcher/servers_dat.h"
#include "shared/resource_ids.h"
#include "shared/system.h"

using Microsoft::WRL::ComPtr;

namespace {

constexpr uint32_t AVATAR_SIZE = 8;
constexpr size_t AVATAR_BYTES = AVATAR_SIZE * AVATAR_SIZE * 4;
constexpr float BLUR_MARGIN = 40.0f;
constexpr float BLUR_SIGMA = 22.0f;
constexpr float BLUR_SHADE = 0.8f;

uint32_t to_px(float v) {
    return static_cast<uint32_t>(std::max(std::round(v), 1.0f));
}

double now_ms() {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

}

HRESULT Renderer::init() {
    HRESULT hr = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d_.GetAddressOf());
    if (FAILED(hr) || FAILED(hr = fonts_.init()) || FAILED(hr = icons_.init(d2d_.Get()))) {
        return hr;
    }
    logo_src_ = decode_png(load_resource(IDR_LOGO));
    wall_src_ = decode_png(load_resource(IDR_WALLPAPER));
    return S_OK;
}

void Renderer::discard() {
    bitmaps_ = {};
    bitmap_dpi_ = 0;
    brush_.Reset();
    target_.Reset();
    hwnd_target_.Reset();
}

ComPtr<ID2D1Bitmap> Renderer::make_bitmap(const uint8_t* bgra, uint32_t w, uint32_t h, float dpi) const {
    D2D1_BITMAP_PROPERTIES props{{DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}, dpi, dpi};
    ComPtr<ID2D1Bitmap> bitmap;
    target_->CreateBitmap({w, h}, bgra, w * 4, props, &bitmap);
    return bitmap;
}

ComPtr<ID2D1Bitmap> Renderer::make_scaled(const RgbaImage& src, float w, float h) const {
    uint32_t px_w = std::min(to_px(w), src.width);
    uint32_t px_h = std::min(to_px(h), src.height);
    return make_bitmap(downsample_to_bgra_premul(src, px_w, px_h).data(), px_w, px_h, 96.0f);
}

void Renderer::set_avatar(const std::string& uuid, const Bytes& bgra) {
    if (!target_ || bgra.size() != AVATAR_BYTES) {
        return;
    }
    if (auto bitmap = make_bitmap(bgra.data(), AVATAR_SIZE, AVATAR_SIZE, 96.0f)) {
        bitmaps_.avatars[uuid] = bitmap;
    }
}

void Renderer::rebuild_bitmaps(uint32_t dpi) {
    if (!target_) {
        return;
    }
    bitmaps_.server_icons.clear();
    float scale = static_cast<float>(dpi) / 96.0f;
    if (logo_src_) {
        auto build = [&](float logo_w) {
            uint32_t px = to_px(logo_w / LOGO_W * LOGO_IMAGE * scale);
            return make_bitmap(downsample_to_bgra_premul(*logo_src_, px, px).data(), px, px, static_cast<float>(dpi));
        };
        bitmaps_.logo_home = build(LOGO_HOME_W);
        bitmaps_.logo_about = build(LOGO_ABOUT_W);
    }
    if (wall_src_) {
        float w = static_cast<float>(BASE_WIDTH) * scale;
        float h = static_cast<float>(BASE_HEIGHT) * scale;
        Cover cover = cover_fit(static_cast<float>(wall_src_->width), static_cast<float>(wall_src_->height), w, h);
        bitmaps_.wall = make_scaled(*wall_src_, cover.w, cover.h);
        uint32_t px_w = to_px(w);
        uint32_t px_h = to_px(h);
        Bytes blurred = blurred_cover(*wall_src_, px_w, px_h, BLUR_MARGIN * scale, BLUR_SIGMA * scale, colors::BASE, BLUR_SHADE);
        bitmaps_.wall_blurred = make_bitmap(blurred.data(), px_w, px_h, static_cast<float>(dpi));
    }
    bitmap_dpi_ = dpi;
}

void Renderer::load_server_icon(const std::string& icon, uint32_t dpi) {
    if (icon.empty() || bitmaps_.server_icons.contains(icon)) {
        return;
    }
    ServerIcon& bitmaps = bitmaps_.server_icons[icon];
    auto png = servers_dat::decode_icon(icon);
    auto image = png ? decode_png(*png) : std::nullopt;
    if (image) {
        float scale = static_cast<float>(dpi) / 96.0f;
        bitmaps.row = make_scaled(*image, SERVER_ICON * scale, SERVER_ICON * scale);
        bitmaps.quick = make_scaled(*image, QUICK_ICON * scale, QUICK_ICON * scale);
    }
}

HRESULT Renderer::ensure_target(HWND hwnd, uint32_t dpi) {
    if (!target_) {
        RECT rc{};
        if (!GetClientRect(hwnd, &rc)) {
            return E_FAIL;
        }
        D2D1_SIZE_U size{static_cast<UINT32>(std::max(rc.right - rc.left, 1L)), static_cast<UINT32>(std::max(rc.bottom - rc.top, 1L))};
        HRESULT hr = d2d_->CreateHwndRenderTarget(D2D1::RenderTargetProperties(), D2D1_HWND_RENDER_TARGET_PROPERTIES{hwnd, size, D2D1_PRESENT_OPTIONS_NONE}, &hwnd_target_);
        if (FAILED(hr)) {
            return hr;
        }
        target_ = hwnd_target_;
        target_->SetDpi(static_cast<float>(dpi), static_cast<float>(dpi));
        target_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        target_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
    }
    return S_OK;
}

void Renderer::resize(uint32_t w, uint32_t h, uint32_t dpi) {
    if (hwnd_target_) {
        hwnd_target_->Resize(D2D1_SIZE_U{std::max(w, 1u), std::max(h, 1u)});
        hwnd_target_->SetDpi(static_cast<float>(dpi), static_cast<float>(dpi));
    }
    if (bitmap_dpi_ != dpi) {
        rebuild_bitmaps(dpi);
    }
}

void Renderer::draw(HWND hwnd, uint32_t dpi, const UiState& state) {
    RECT rc{};
    if (FAILED(ensure_target(hwnd, dpi)) || !GetClientRect(hwnd, &rc)) {
        return;
    }
    float scale = static_cast<float>(dpi) / 96.0f;
    paint(dpi, static_cast<float>(rc.right - rc.left) / scale, static_cast<float>(rc.bottom - rc.top) / scale, state, now_ms());
}

void Renderer::paint(uint32_t dpi, float w, float h, const UiState& state, double now) {
    if (bitmap_dpi_ != dpi) {
        rebuild_bitmaps(dpi);
    }
    for (const auto& [uuid, bgra] : state.avatars) {
        if (!bitmaps_.avatars.contains(uuid)) {
            set_avatar(uuid, bgra);
        }
    }
    for (const ServerEntry& server : state.servers) {
        load_server_icon(server.icon, dpi);
    }
    if (!brush_ && FAILED(target_->CreateSolidColorBrush(to_color(colors::WHITE, 1.0f), &brush_))) {
        discard();
        return;
    }
    motion_.frame(state, now);
    target_->BeginDraw();
    Painter(target_.Get(), brush_.Get(), fonts_, icons_, bitmaps_, state, &motion_, w, h, static_cast<float>(dpi) / 96.0f).draw();
    if (FAILED(target_->EndDraw())) {
        discard();
    }
}

Hit Renderer::hit_test(const UiState& state, float x, float y, float w, float h) const {
    return HitTester(state, fonts_, x, y, w, h).run();
}