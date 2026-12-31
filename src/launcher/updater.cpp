#include "launcher/updater.h"

#include "launcher/http.h"
#include "launcher/release_assets.h"
#include "shared/files.h"
#include "shared/paths.h"
#include "shared/system.h"
#include "shared/version.h"

namespace {

bool start_setup(const std::string& setup_path) {
    std::wstring file = wide(setup_path);
    std::wstring args = L"/update " + std::to_wstring(GetCurrentProcessId());
    HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    SHELLEXECUTEINFOW info{};
    info.cbSize = sizeof(info);
    info.fMask = SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    info.lpVerb = L"runas";
    info.lpFile = file.c_str();
    info.lpParameters = args.c_str();
    info.nShow = SW_SHOWNORMAL;
    bool started = ShellExecuteExW(&info) != FALSE;
    if (SUCCEEDED(com)) {
        CoUninitialize();
    }
    return started;
}

}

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
        if (start_setup(setup_path)) {
            tx.send(events::UpdateStarting{});
        } else {
            tx.send(events::Toast{"Update not installed", "Com asks again the next time it starts."});
        }
    }).detach();
}

}