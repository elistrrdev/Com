#pragma once

struct SysInfo {
    std::string cpu;
    uint64_t ram_gb = 0;
    std::string gpu;
    std::string java;

    static SysInfo gather(const std::string& java_dir);
    void update_java(const std::string& java_dir);
    std::array<std::pair<const char*, std::string>, 4> lines() const;
};