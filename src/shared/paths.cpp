#include "shared/paths.h"

#include "shared/files.h"

namespace paths {

namespace {

std::string under_root(std::string_view name) {
    return files::join(data_root(), name);
}

}

std::string data_root() {
    if (auto appdata = files::env(L"APPDATA")) {
        return files::join(*appdata, "Com-Client");
    }
    if (auto profile = files::env(L"USERPROFILE")) {
        return files::join(*profile, "AppData\\Roaming\\Com-Client");
    }
    return "Com-Client";
}

std::string config_dir() { return under_root("config"); }
std::string game_dir() { return under_root("game"); }
std::string versions_dir() { return under_root("versions"); }
std::string assets_dir() { return under_root("assets"); }
std::string libraries_dir() { return under_root("libraries"); }
std::string jre_dir() { return under_root("jre"); }
std::string java8_dir() { return under_root("jre\\java8"); }
std::string downloads_dir() { return under_root("downloads"); }
std::string logs_dir() { return under_root("logs"); }
std::string core_dir() { return under_root("core"); }
std::string avatars_dir() { return under_root("avatars"); }
std::string temp_dir() { return files::join(files::temp_dir(), "Com-temp"); }

DWORD ensure_data_layout() {
    for (const char* dir : {
             "config",
             "game",
             "versions\\1.7.10",
             "versions\\1.8.9",
             "assets\\indexes",
             "assets\\objects",
             "libraries",
             "jre\\java8",
             "downloads",
             "logs",
             "crash-reports",
             "core\\1.7.10",
             "core\\1.8.9",
             "avatars",
         }) {
        if (DWORD err = files::create_dirs(under_root(dir))) {
            return err;
        }
    }
    return ERROR_SUCCESS;
}

}