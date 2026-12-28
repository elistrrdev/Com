#include "launcher/updater.h"

#include "launcher/http.h"
#include "launcher/release_assets.h"
#include "shared/files.h"
#include "shared/paths.h"
#include "shared/system.h"
#include "shared/version.h"

namespace updater {

bool is_installed_copy() {
    std::string install_dir = registry::read_sz(HKEY_LOCAL_MACHINE, version::APP_REG_KEY, "InstallPath", RRF_SUBKEY_WOW6464KEY);
    auto dir = files::parent(files::self_exe());
    return !install_dir.empty() && dir && text::iequals(*dir, install_dir);
}

void spawn_check(EventChannel tx) {
    if (!is_installed_copy()) {
        return;
    }
    std::thread([tx = std::move(tx)] {
        auto latest = find_latest_release_asset(version::RELEASES_API_URL, version::INSTALLER_NAME, version::APP_VERSION);
        if (!latest) {
            return;
        }
        tx.send(events::Toast{"Update found", "Downloading Com " + latest->tag + "..."});
        auto bytes = http::get_bytes(latest->url);
        if (!bytes) {
            return;
        }
        if (!latest->verifies(*bytes)) {
            tx.send(events::Toast{"Update failed", "The download did not match its checksum."});
            return;
        }
        std::string tmp = paths::temp_dir();
        files::create_dirs(tmp);
        std::string setup_path = files::join(tmp, "Com-Update-" + latest->tag + ".exe");
        if (files::write(setup_path, *bytes)) {
            return;
        }
        std::string args = "/update " + std::to_string(GetCurrentProcessId());
        tx.send(events::UpdateStarting{});
        ShellExecuteW(nullptr, L"runas", wide(setup_path).c_str(), wide(args).c_str(), nullptr, SW_SHOW);
    }).detach();
}

}