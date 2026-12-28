#pragma once

#include "launcher/ui_state.h"

class HitTester {
public:
    HitTester(const UiState& state, float code_copy_x, float x, float y, float w, float h)
        : state_(state), code_copy_x_(code_copy_x), x_(x), y_(y), w_(w), h_(h) {}

    Hit run() const;

private:
    using Found = std::optional<Hit>;

    Hit modal() const;
    Found accounts_menu() const;
    Found presets_menu() const;
    Found top_bar() const;
    Found home() const;
    Found servers() const;
    Found settings() const;
    Found settings_game() const;
    Found settings_launcher() const;
    Found settings_reset() const;
    Found about() const;

    bool over(float x, float y, float w, float h) const;
    Found choice_row(float y, size_t count, Hit::Kind hit) const;

    const UiState& state_;
    float code_copy_x_;
    float x_;
    float y_;
    float w_;
    float h_;
};