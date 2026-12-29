#pragma once

#include "launcher/layout.h"

class HitTester {
public:
    HitTester(const UiState& state, const Fonts& fonts, float x, float y, float w, float h) : state_(state), at_(state, fonts, w, h), x_(x), y_(y) {}

    Hit run() const;

private:
    using Found = std::optional<Hit>;

    Hit modal() const;
    Hit menu() const;
    Found top_bar() const;
    Found home() const;
    Found servers() const;
    Found settings() const;
    Found setting(size_t index, const SettingRow& row) const;
    Found about() const;
    bool over(const D2D1_RECT_F& r) const;

    const UiState& state_;
    Layout at_;
    float x_;
    float y_;
};