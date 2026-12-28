#pragma once

#include "launcher/jre.h"

namespace mod_updater {

enum class Component {
    Mod,
    Optimizer,
};

std::optional<std::string> ensure_jar(Component component, const std::string& version_id, const StatusFn& status);
std::optional<std::string> read_installed_tag(Component component, const std::string& version_id);

}