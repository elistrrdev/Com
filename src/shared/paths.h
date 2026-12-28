#pragma once

namespace paths {

std::string data_root();
std::string config_dir();
std::string game_dir();
std::string versions_dir();
std::string assets_dir();
std::string libraries_dir();
std::string jre_dir();
std::string java8_dir();
std::string downloads_dir();
std::string logs_dir();
std::string core_dir();
std::string avatars_dir();
std::string temp_dir();
DWORD ensure_data_layout();

}