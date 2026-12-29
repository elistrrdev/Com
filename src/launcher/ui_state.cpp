#include "launcher/ui_state.h"

#include "launcher/geometry.h"
#include "launcher/setting_rows.h"

namespace {

constexpr uint32_t TOAST_SECONDS = 5;

}

void UiState::push_toast(std::string title, std::string subtitle) {
    toast = ToastState{std::move(title), std::move(subtitle), false, TOAST_SECONDS};
}

void UiState::push_error(std::string title, std::string subtitle) {
    toast = ToastState{std::move(title), std::move(subtitle), true, TOAST_SECONDS};
}

uint32_t UiState::max_ram_mb() const {
    uint32_t mb = static_cast<uint32_t>(std::max<uint64_t>(sysinfo.ram_gb, 2)) * 1024;
    return std::clamp(mb, 2048u, 32768u);
}

float UiState::max_scroll_settings() const {
    float content = static_cast<float>(setting_rows(*this).size()) * setting_row_height(settings_sub);
    return std::max(content - SETTINGS_VIEW_H, 0.0f);
}

float UiState::max_scroll_servers() const {
    float gap = SERVER_ROW_STEP - SERVER_ROW_H;
    float content = static_cast<float>(server_row(servers.size())) * SERVER_ROW_STEP - gap;
    return std::max(content - (static_cast<float>(BASE_HEIGHT) - SERVERS_TOP - EDGE), 0.0f);
}

size_t UiState::quick_count() const {
    return std::min(servers.size(), QUICK_MAX);
}