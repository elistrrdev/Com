#include "launcher/motion.h"

namespace {

constexpr double ENTER_MS = 240.0;
constexpr double LEAVE_MS = 120.0;
constexpr double FOLLOW_MS = 220.0;

std::array<size_t, Motion::PARTS> shown_parts(const UiState& state) {
    return {
        static_cast<size_t>(state.active_tab) + 1,
        static_cast<size_t>(state.settings_sub) + 1,
        static_cast<size_t>(state.menu),
        state.ms_modal_open ? 1u : 0u,
        state.toast ? 1u : 0u,
    };
}

}

float Motion::value(const Glide& glide, double now) {
    float left = 1.0f - static_cast<float>(std::clamp((now - glide.start) / glide.ms, 0.0, 1.0));
    return glide.to + (glide.from - glide.to) * left * left * left;
}

void Motion::step(Phase& phase, size_t id) {
    if (id != phase.id) {
        float shown = value(phase.in, now_);
        float back = phase.old && phase.old_id == id ? value(phase.out, now_) : 0.0f;
        if (phase.id != 0) {
            phase.old = last_;
            phase.old_id = phase.id;
            phase.out = {shown, 0.0f, now_, LEAVE_MS};
        } else if (phase.old_id == id) {
            phase.old.reset();
        }
        phase.side = id > phase.id ? 1.0f : -1.0f;
        phase.in = {back, 1.0f, now_, ENTER_MS};
        phase.id = id;
    }
    if (!moving(phase.out)) {
        phase.old.reset();
    }
    running_ |= phase.old || (phase.id != 0 && moving(phase.in));
}

void Motion::frame(const UiState& state, double now) {
    if (!state.settings.animations) {
        *this = {};
        return;
    }
    now_ = now;
    running_ = false;
    std::erase_if(glides_, [&](const auto& item) { return item.second.seen != frame_; });
    ++frame_;
    std::array<size_t, PARTS> ids = shown_parts(state);
    bool new_page = ids[Page] != phases_[Page].id;
    for (size_t part = 0; part < PARTS; ++part) {
        if (!last_ || (part == Panel && new_page)) {
            phases_[part] = {};
            phases_[part].id = ids[part];
        }
        step(phases_[part], ids[part]);
    }
    last_ = std::make_shared<const UiState>(state);
}

Motion::View Motion::view(Part part) const {
    const Phase& phase = phases_[part];
    bool sideways = part == Page || part == Panel;
    return {
        phase.old.get(),
        value(phase.in, now_),
        value(phase.out, now_),
        sideways ? phase.side : 1.0f,
        sideways ? -phase.side : 1.0f,
    };
}

float Motion::follow(size_t key, float target) {
    auto [it, added] = glides_.try_emplace(key, Glide{target, target});
    Glide& glide = it->second;
    glide.seen = frame_;
    if (glide.to != target) {
        glide = {value(glide, now_), target, now_, FOLLOW_MS, frame_};
    }
    running_ |= glide.from != glide.to && moving(glide);
    return value(glide, now_);
}