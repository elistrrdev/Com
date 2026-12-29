#include "launcher/sysinfo.h"

#include "shared/files.h"
#include "shared/system.h"
#include "shared/text.h"

namespace {

constexpr double GIB = 1024.0 * 1024.0 * 1024.0;

std::string read_hklm_sz(const std::string& subkey, const char* name) {
    return std::string(text::trim(registry::read_sz(HKEY_LOCAL_MACHINE, subkey.c_str(), name)));
}

std::string detect_gpu() {
    for (int i = 0; i < 8; ++i) {
        std::string name = read_hklm_sz("SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}\\000" + std::to_string(i), "DriverDesc");
        std::string lower = text::lower(name);
        if (!name.empty() && lower.find("microsoft basic") == std::string::npos && lower.find("virtual") == std::string::npos) {
            return name;
        }
    }
    return "Unknown";
}

std::string java_version(const std::string& java_dir) {
    constexpr std::string_view KEY = "JAVA_VERSION=\"";
    if (!files::exists(files::join(java_dir, "bin\\java.exe"))) {
        return "Not installed yet";
    }
    std::string release = files::read_text(files::join(java_dir, "release")).value_or("");
    size_t start = release.find(KEY);
    if (start == std::string::npos) {
        return "1.8.0";
    }
    start += KEY.size();
    return release.substr(start, release.find('"', start) - start);
}

}

SysInfo SysInfo::gather(const std::string& java_dir) {
    SysInfo info;
    info.cpu = read_hklm_sz("HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", "ProcessorNameString");
    if (info.cpu.empty()) {
        info.cpu = "Unknown";
    }
    MEMORYSTATUSEX mem{sizeof(mem)};
    uint64_t total = GlobalMemoryStatusEx(&mem) ? mem.ullTotalPhys : 8ull * 1024 * 1024 * 1024;
    info.ram_gb = static_cast<uint64_t>(std::max(std::round(static_cast<double>(total) / GIB), 1.0));
    info.gpu = detect_gpu();
    info.update_java(java_dir);
    return info;
}

void SysInfo::update_java(const std::string& java_dir) {
    java = java_version(java_dir);
}

std::array<std::pair<const char*, std::string>, 4> SysInfo::lines() const {
    return {{
        {"Processor", cpu},
        {"Memory", std::to_string(ram_gb) + " GB"},
        {"Graphics", gpu},
        {"Java", java},
    }};
}