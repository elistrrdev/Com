#pragma once

struct SysInfo {
    std::string cpu;
    std::string cpu_sub;
    uint64_t ram_gb = 0;
    std::string ram_label;
    std::string gpu;
    std::string gpu_sub;
    std::string java_label;
    std::string locale;

    static SysInfo gather(const std::string& java_dir);
};