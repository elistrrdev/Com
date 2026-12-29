#pragma once

#include "launcher/ui_state.h"

struct SettingRow {
    enum class Control {
        Memory,
        Switch,
        WindowSize,
        Input,
        Choice,
        Folder,
        Button,
    };

    Control control;
    const char* title;
    const char* note = "";
    Hit::Kind hit = Hit::None;
    bool on = false;
    size_t active = 0;
    std::vector<const char*> choices;
    TextField field = TextField::None;
    std::string value;
    const char* placeholder = "";
    bool danger = false;
};

std::vector<SettingRow> setting_rows(const UiState& state);
float setting_row_height(SettingsSub sub);
const char* reset_label(const UiState& state, const SettingRow& row);