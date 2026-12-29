#include "launcher/sysinfo.h"

#include "shared/files.h"
#include "shared/system.h"

namespace {

constexpr double GIB = 1024.0 * 1024.0 * 1024.0;

std::string read_hklm_sz(const std::string& subkey, const char* name) {
    return std::string(text::trim(registry::read_sz(HKEY_LOCAL_MACHINE, subkey.c_str(), name)));
}

void detect_gpu(SysInfo& info) {
    for (int idx = 0; idx < 8; ++idx) {
        std::string key = "SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}\\000" + std::to_string(idx);
        std::string desc = read_hklm_sz(key, "DriverDesc");
        std::string lower = text::lower(desc);
        if (desc.empty() || lower.find("microsoft basic") != std::string::npos || lower.find("virtual") != std::string::npos) {
            continue;
        }
        std::string driver = read_hklm_sz(key, "DriverVersion");
        uint32_t vram = registry::read_u32(HKEY_LOCAL_MACHINE, key.c_str(), "HardwareInformation.MemorySize").value_or(0);
        std::string vram_gb;
        if (vram >= 512u * 1024 * 1024) {
            vram_gb = std::to_string(static_cast<uint64_t>(std::round(vram / GIB))) + " GB";
        }
        info.gpu = desc;
        if (!vram_gb.empty() && !driver.empty()) {
            info.gpu_sub = vram_gb + "  (" + driver + ")";
        } else if (!vram_gb.empty() || !driver.empty()) {
            info.gpu_sub = vram_gb + driver;
        } else {
            info.gpu_sub = "Graphics adapter";
        }
        return;
    }
    info.gpu = "Unknown GPU";
}

std::string detect_java(const std::string& java_dir) {
    if (files::exists(files::join(java_dir, "bin\\java.exe"))) {
        return "JRE 8";
    }
    auto home = files::env(L"JAVA_HOME");
    if (home && files::exists(files::join(*home, "bin\\java.exe"))) {
        return home->find('8') != std::string::npos ? "JDK 8" : "System";
    }
    return "Auto";
}

}

SysInfo SysInfo::gather(const std::string& java_dir) {
    constexpr char CPU_KEY[] = "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0";
    SysInfo info;
    info.cpu = read_hklm_sz(CPU_KEY, "ProcessorNameString");
    if (info.cpu.empty()) {
        info.cpu = "Unknown CPU";
    }
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    std::string threads = std::to_string(si.dwNumberOfProcessors);
    if (auto mhz = registry::read_u32(HKEY_LOCAL_MACHINE, CPU_KEY, "~MHz")) {
        info.cpu_sub = text::fixed(static_cast<float>(*mhz) / 1000.0f, 2) + " GHz  (" + threads + " threads, x64)";
    } else {
        info.cpu_sub = threads + " threads (x64)";
    }

    MEMORYSTATUSEX mem{sizeof(mem)};
    uint64_t total = GlobalMemoryStatusEx(&mem) ? mem.ullTotalPhys : 8ull * 1024 * 1024 * 1024;
    info.ram_gb = static_cast<uint64_t>(std::max(std::round(static_cast<double>(total) / GIB), 1.0));
    info.ram_label = std::to_string(info.ram_gb) + " GB System Memory";
    detect_gpu(info);
    info.java_label = detect_java(java_dir);
    info.locale = "en-US";
    return info;
}