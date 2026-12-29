#include "launcher/fonts.h"

#include "shared/resource_ids.h"
#include "shared/system.h"
#include "shared/text.h"

using Microsoft::WRL::ComPtr;

namespace {

constexpr float NO_LIMIT = 10000.0f;
constexpr float CODE_SPACING = 2.0f;

struct FontSpec {
    Font font;
    float size;
    DWRITE_FONT_WEIGHT weight;
};

constexpr FontSpec FONT_SPECS[] = {
    {Font::Text, 14.0f, DWRITE_FONT_WEIGHT_MEDIUM},
    {Font::Light, 14.0f, DWRITE_FONT_WEIGHT_NORMAL},
    {Font::Strong, 14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD},
    {Font::Small, 12.5f, DWRITE_FONT_WEIGHT_NORMAL},
    {Font::Nav, 15.0f, DWRITE_FONT_WEIGHT_MEDIUM},
    {Font::Name, 15.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD},
    {Font::Address, 13.0f, DWRITE_FONT_WEIGHT_NORMAL},
    {Font::Title, 21.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD},
    {Font::Modal, 20.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD},
    {Font::Code, 23.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD},
};

ComPtr<IDWriteFontCollection> load_barlow(IDWriteFactory* dwrite) {
    ComPtr<IDWriteFactory5> f5;
    ComPtr<IDWriteInMemoryFontFileLoader> loader;
    ComPtr<IDWriteFontSetBuilder1> builder;
    if (FAILED(dwrite->QueryInterface(IID_PPV_ARGS(&f5))) || FAILED(f5->CreateInMemoryFontFileLoader(&loader)) || FAILED(f5->RegisterFontFileLoader(loader.Get())) || FAILED(f5->CreateFontSetBuilder(&builder))) {
        return nullptr;
    }
    for (int id : {IDR_BARLOW_REGULAR, IDR_BARLOW_MEDIUM, IDR_BARLOW_SEMIBOLD}) {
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

}

HRESULT Fonts::init() {
    HRESULT hr = DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(factory_.GetAddressOf()));
    if (FAILED(hr)) {
        return hr;
    }
    auto collection = load_barlow(factory_.Get());
    const wchar_t* family = collection ? L"Barlow" : L"Segoe UI";
    for (const FontSpec& spec : FONT_SPECS) {
        auto& format = formats_[static_cast<size_t>(spec.font)];
        hr = factory_->CreateTextFormat(family, collection.Get(), spec.weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, spec.size, L"en-us", &format);
        if (FAILED(hr)) {
            return hr;
        }
        format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        ComPtr<IDWriteInlineObject> dots;
        if (SUCCEEDED(factory_->CreateEllipsisTrimmingSign(format.Get(), &dots))) {
            DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
            format->SetTrimming(&trimming, dots.Get());
        }
    }
    return S_OK;
}

ComPtr<IDWriteTextLayout> Fonts::layout(Font font, std::string_view s, float max_w, float max_h, bool wrap) const {
    std::wstring text = wide(s);
    UINT32 length = static_cast<UINT32>(text.size());
    ComPtr<IDWriteTextLayout> out;
    if (FAILED(factory_->CreateTextLayout(text.c_str(), length, get(font), std::max(max_w, 0.0f), std::max(max_h, 0.0f), &out))) {
        return nullptr;
    }
    if (wrap) {
        out->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
    }
    ComPtr<IDWriteTextLayout1> spaced;
    if (font == Font::Code && SUCCEEDED(out.As(&spaced))) {
        spaced->SetCharacterSpacing(0.0f, CODE_SPACING, 0.0f, {0, length});
    }
    return out;
}

float Fonts::width(Font font, std::string_view s) const {
    auto text = layout(font, s, NO_LIMIT, NO_LIMIT);
    DWRITE_TEXT_METRICS m{};
    return text && SUCCEEDED(text->GetMetrics(&m)) ? m.widthIncludingTrailingWhitespace : 0.0f;
}

float Fonts::height(Font font, std::string_view s, float max_w) const {
    auto text = layout(font, s, max_w, NO_LIMIT, true);
    DWRITE_TEXT_METRICS m{};
    return text && SUCCEEDED(text->GetMetrics(&m)) ? m.height : 0.0f;
}