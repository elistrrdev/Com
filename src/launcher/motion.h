#pragma once

#include "launcher/ui_state.h"

enum Follow : size_t {
    FOLLOW_TAB = 256,
    FOLLOW_SIDE,
    FOLLOW_WALL,
    FOLLOW_ADVANCED,
};

class Motion {
public:
    enum Part : size_t {
        Page,
        Panel,
        Dropdown,
        SignIn,
        Notice,
        PARTS,
    };

    struct View {
        const UiState* old = nullptr;
        float in = 1.0f;
        float out = 0.0f;
        float in_side = 1.0f;
        float out_side = 1.0f;
    };

    void frame(const UiState& state, double now);
    View view(Part part) const;
    float follow(size_t key, float target);
    bool running() const { return running_; }

private:
    struct Glide {
        float from = 1.0f;
        float to = 1.0f;
        double start = 0.0;
        double ms = 1.0;
        uint64_t seen = 0;
    };

    struct Phase {
        size_t id = 0;
        size_t old_id = 0;
        std::shared_ptr<const UiState> old;
        Glide in;
        Glide out;
        float side = 1.0f;
    };

    static float value(const Glide& glide, double now);
    bool moving(const Glide& glide) const { return now_ < glide.start + glide.ms; }
    void step(Phase& phase, size_t id);

    std::array<Phase, PARTS> phases_;
    std::map<size_t, Glide> glides_;
    std::shared_ptr<const UiState> last_;
    double now_ = 0.0;
    uint64_t frame_ = 0;
    bool running_ = false;
};