#pragma once

enum class Font {
    Text,
    Light,
    Strong,
    Small,
    Nav,
    Name,
    Address,
    Title,
    Modal,
    Code,
    Count,
};

class Fonts {
public:
    HRESULT init();
    IDWriteTextFormat* get(Font font) const { return formats_[static_cast<size_t>(font)].Get(); }
    Microsoft::WRL::ComPtr<IDWriteTextLayout> layout(Font font, std::string_view s, float max_w, float max_h, bool wrap = false) const;
    float width(Font font, std::string_view s) const;
    float height(Font font, std::string_view s, float max_w) const;

private:
    Microsoft::WRL::ComPtr<IDWriteFactory> factory_;
    std::array<Microsoft::WRL::ComPtr<IDWriteTextFormat>, static_cast<size_t>(Font::Count)> formats_;
};