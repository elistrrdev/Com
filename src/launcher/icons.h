#pragma once

enum class Icon {
    Minimize,
    Close,
    Check,
    Plus,
    Refresh,
    Edit,
    Folder,
    Game,
    Window,
    Info,
    User,
    Copy,
    Play,
    Count,
};

class IconSet {
public:
    HRESULT init(ID2D1Factory* d2d);
    void draw(ID2D1RenderTarget* rt, Icon icon, ID2D1Brush* brush, float x, float y, float size, float line) const;

private:
    std::array<Microsoft::WRL::ComPtr<ID2D1PathGeometry>, static_cast<size_t>(Icon::Count)> shapes_;
    Microsoft::WRL::ComPtr<ID2D1StrokeStyle> round_;
};

HICON icon_from_png(int resource_id, uint32_t size);