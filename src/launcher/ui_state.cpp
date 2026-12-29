#include "launcher/ui_state.h"

#include "launcher/geometry.h"

void UiState::push_toast(std::string title, std::string subtitle) {
    toast = ToastState{std::move(title), std::move(subtitle), 5};
}

void UiState::toggle_version() {
    settings.selected_version = settings.selected_version == "1.8.9" ? "1.7.10" : "1.8.9";
    settings.save();
}

uint32_t UiState::max_ram_mb() const {
    uint32_t mb = static_cast<uint32_t>(std::max<uint64_t>(sysinfo.ram_gb, 2)) * 1024;
    return std::clamp(mb, 2048u, 32768u);
}

float UiState::max_scroll_settings() const {
    if (!settings.show_advanced) {
        return 0.0f;
    }
    switch (settings_sub) {
    case SettingsSub::Game:
        return 64.0f;
    case SettingsSub::Launcher:
        return 168.0f;
    default:
        return 0.0f;
    }
}

float UiState::max_scroll_servers() const {
    float rows = static_cast<float>((servers.size() + 2) / 3);
    return std::max(140.0f + rows * SERVER_ROW_H - (static_cast<float>(BASE_HEIGHT) - FOOTER_H), 0.0f);
}