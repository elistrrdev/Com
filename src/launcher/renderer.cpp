#include "launcher/renderer.h"

#include "launcher/hit_test.h"
#include "launcher/servers_dat.h"
#include "shared/resource_ids.h"
#include "shared/system.h"

namespace {

constexpr uint32_t AVATAR_SIZE = 8;
constexpr size_t AVATAR_BYTES = AVATAR_SIZE * AVATAR_SIZE * 4;

ComPtr<IDWriteFontCollection> load_barlow(IDWriteFactory* dwrite) {
    ComPtr<IDWriteFactory5> f5;
    ComPtr<IDWriteInMemoryFontFileLoader> loader;
    ComPtr<IDWriteFontSetBuilder1> builder;
    if (FAILED(dwrite->QueryInterface(IID_PPV_ARGS(&f5))) || FAILED(f5->CreateInMemoryFontFileLoader(&loader)) || FAILED(f5->RegisterFontFileLoader(loader.Get())) || FAILED(f5->CreateFontSetBuilder(&builder))) {
        return nullptr;
    }
    for (int id : {IDR_BARLOW_REGULAR, IDR_BARLOW_MEDIUM, IDR_BARLOW_SEMIBOLD, IDR_BARLOW_BOLD, IDR_BARLOW_EXTRABOLD}) {
        auto data = load_resource(id);
        ComPtr<IDWriteFontFile> file;
        if (SUCCEEDED(loader->CreateInMemoryFontFileReference(dwrite, data.data(), static_cast<UINT32>(data.size()), nullptr, &file))) {
            builder->AddFontFile(file.Get());
        }
    }
    ComPtr<IDWriteFontSet> set;
    ComPtr<IDWriteFontCollection1> collection;
    if (FAILED(builder->CreateFontSet(&set)) || FAILED(f5->CreateFontCollectionFromFontSet(set.Get(), &collection))) {
        return nullptr;
    }
    return collection;
}

struct FormatSpec {
    ComPtr<IDWriteTextFormat> TextFormats::*slot;
    float size;
    int weight;
    DWRITE_TEXT_ALIGNMENT halign;
    DWRITE_PARAGRAPH_ALIGNMENT valign;
    bool nowrap;
};

constexpr auto LEFT = DWRITE_TEXT_ALIGNMENT_LEADING;
constexpr auto MIDDLE = DWRITE_TEXT_ALIGNMENT_CENTER;
constexpr auto RIGHT = DWRITE_TEXT_ALIGNMENT_TRAILING;
constexpr auto TOP = DWRITE_PARAGRAPH_ALIGNMENT_NEAR;
constexpr auto VCENTER = DWRITE_PARAGRAPH_ALIGNMENT_CENTER;

const FormatSpec FORMAT_SPECS[] = {
    {&TextFormats::nav, 13.0f, DWRITE_FONT_WEIGHT_BOLD, MIDDLE, VCENTER, true},
    {&TextFormats::btn, 13.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, MIDDLE, VCENTER, true},
    {&TextFormats::btn_left, 13.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, LEFT, VCENTER, true},
    {&TextFormats::hero, 22.0f, 800, MIDDLE, VCENTER, true},
    {&TextFormats::title, 27.0f, DWRITE_FONT_WEIGHT_BOLD, LEFT, VCENTER, true},
    {&TextFormats::section, 14.5f, DWRITE_FONT_WEIGHT_BOLD, LEFT, VCENTER, true},
    {&TextFormats::body, 13.0f, DWRITE_FONT_WEIGHT_NORMAL, LEFT, TOP, false},
    {&TextFormats::body_bold, 14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, LEFT, VCENTER, true},
    {&TextFormats::body_center, 13.0f, DWRITE_FONT_WEIGHT_NORMAL, MIDDLE, VCENTER, false},
    {&TextFormats::small_left, 12.0f, DWRITE_FONT_WEIGHT_MEDIUM, LEFT, VCENTER, true},
    {&TextFormats::small_right, 12.0f, DWRITE_FONT_WEIGHT_NORMAL, RIGHT, VCENTER, true},
    {&TextFormats::small_center, 11.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, MIDDLE, VCENTER, true},
    {&TextFormats::tooltip, 12.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, MIDDLE, VCENTER, true},
    {&TextFormats::code, 21.0f, 800, MIDDLE, VCENTER, true},
};

uint32_t scaled_px(float dip, float scale, float min) {
    return static_cast<uint32_t>(std::max(std::round(dip * scale), min));
}

uint32_t height_for(const RgbaImage& src, uint32_t width) {
    float ratio = static_cast<float>(src.height) / static_cast<float>(std::max(src.width, 1u));
    return static_cast<uint32_t>(std::max(std::round(static_cast<float>(width) * ratio), 32.0f));
}

}

HRESULT Renderer::init() {
    HRESULT hr = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d_.GetAddressOf());
    if (FAILED(hr)) {
        return hr;
    }
    hr = DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(dwrite_.GetAddressOf()));
    if (FAILED(hr)) {
        return hr;
    }
    auto collection = load_barlow(dwrite_.Get());
    const wchar_t* family = collection ? L"Barlow" : L"Segoe UI";
    for (const FormatSpec& spec : FORMAT_SPECS) {
        auto& format = formats_.*spec.slot;
        hr = dwrite_->CreateTextFormat(family, collection.Get(), static_cast<DWRITE_FONT_WEIGHT>(spec.weight), DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, spec.size, L"en-us", &format);
        if (FAILED(hr)) {
            return hr;
        }
        format->SetTextAlignment(spec.halign);
        format->SetParagraphAlignment(spec.valign);
        if (spec.nowrap) {
            format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        }
    }
    logo_src_ = decode_png(load_resource(IDR_LOGO));
    logo_grey_src_ = decode_png(load_resource(IDR_LOGO_GREY));
    wall_src_ = decode_png(load_resource(IDR_WALLPAPER));
    banner_src_ = decode_png(load_resource(IDR_RELEASE_BANNER));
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
    auto build = [&](const std::optional<RgbaImage>& src, uint32_t w, uint32_t h, ComPtr<ID2D1Bitmap>& out) {
        out = make_bitmap(downsample_to_bgra_premul(*src, w, h).data(), w, h, static_cast<float>(dpi));
    };
    if (logo_src_) {
        uint32_t px = scaled_px(NAV_LOGO_DIP, scale, 16.0f);
        build(logo_src_, px, px, bitmaps_.logo);
    }
    if (logo_grey_src_) {
        uint32_t px = scaled_px(FOOTER_LOGO_DIP, scale, 12.0f);
        build(logo_grey_src_, px, px, bitmaps_.logo_grey);
    }
    if (wall_src_) {
        uint32_t w = scaled_px(static_cast<float>(BASE_WIDTH), scale, 64.0f);
        build(wall_src_, w, height_for(*wall_src_, w), bitmaps_.wall);
    }
    if (banner_src_) {
        uint32_t w = scaled_px(static_cast<float>(BASE_WIDTH) - 40.0f, scale, 64.0f);
        build(banner_src_, w, height_for(*banner_src_, w), bitmaps_.banner);
    }
    bitmap_dpi_ = dpi;
}

void Renderer::load_server_icon(const std::string& icon, uint32_t dpi) {
    if (icon.empty() || bitmaps_.server_icons.contains(icon)) {
        return;
    }
    ComPtr<ID2D1Bitmap>& bitmap = bitmaps_.server_icons[icon];
    uint32_t px = scaled_px(SERVER_ICON_DIP, static_cast<float>(dpi) / 96.0f, 16.0f);
    auto png = servers_dat::decode_icon(icon);
    auto bgra = png ? decode_png_bgra_sized(*png, px, px) : std::nullopt;
    if (bgra) {
        bitmap = make_bitmap(bgra->data(), px, px, static_cast<float>(dpi));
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
    paint(dpi, static_cast<float>(rc.right - rc.left) / scale, static_cast<float>(rc.bottom - rc.top) / scale, state);
}

void Renderer::paint(uint32_t dpi, float w, float h, const UiState& state) {
    if (bitmap_dpi_ != dpi || !bitmaps_.logo) {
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
    if (!brush_ && FAILED(target_->CreateSolidColorBrush(to_color(0xffffff, 1.0f), &brush_))) {
        discard();
        return;
    }
    target_->BeginDraw();
    Painter(target_.Get(), d2d_.Get(), dwrite_.Get(), brush_.Get(), formats_, bitmaps_, state, w, h).draw();
    if (FAILED(target_->EndDraw())) {
        discard();
    }
}

Hit Renderer::hit_test(const UiState& state, float x, float y, float w, float h) const {
    float copy_x = 0.0f;
    if (state.ms_modal_open && !state.ms_code.empty()) {
        copy_x = ms_code_group(dwrite_.Get(), formats_.code.Get(), std::round((w - 360.0f) * 0.5f), state.ms_code).copy_x;
    }
    return HitTester(state, copy_x, x, y, w, h).run();
}