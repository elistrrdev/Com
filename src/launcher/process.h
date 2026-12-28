#pragma once

#include "shared/result.h"

struct ProcessSpec {
    std::string program;
    std::vector<std::string> args;
    std::string cwd;
    std::vector<std::pair<std::string, std::string>> env;
    DWORD flags = 0;
    bool redirect = false;
    std::string output_file;
};

Result<HANDLE> spawn_process(const ProcessSpec& spec);
DWORD wait_process(HANDLE process);