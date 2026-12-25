use std::path::Path;

use com_shared::paths;
use windows::core::PCWSTR;
use windows::Win32::System::Registry::{
    RegGetValueW, HKEY_LOCAL_MACHINE, RRF_RT_REG_DWORD, RRF_RT_REG_SZ,
};
use windows::Win32::System::SystemInformation::{GlobalMemoryStatusEx, MEMORYSTATUSEX};

use crate::win::wide;

#[derive(Clone, Debug)]
pub struct SysInfo {
    pub cpu: String,
    pub cpu_sub: String,
    pub ram_gb: u64,
    pub ram_label: String,
    pub gpu: String,
    pub gpu_sub: String,
    pub java_label: String,
    pub locale: String,
}

fn read_hklm_sz(subkey: &str, name: &str) -> String {
    let sk = wide(subkey);
    let vn = wide(name);
    let mut buf = vec![0u16; 260];
    let mut size = (buf.len() * 2) as u32;
    let res = unsafe {
        RegGetValueW(
            HKEY_LOCAL_MACHINE,
            PCWSTR(sk.as_ptr()),
            PCWSTR(vn.as_ptr()),
            RRF_RT_REG_SZ,
            None,
            Some(buf.as_mut_ptr() as *mut _),
            Some(&mut size),
        )
    };
    if res.is_ok() && size >= 2 {
        let len = (size as usize / 2).saturating_sub(1);
        String::from_utf16_lossy(&buf[..len]).trim().to_string()
    } else {
        String::new()
    }
}

fn read_hklm_u32(subkey: &str, name: &str) -> Option<u32> {
    let sk = wide(subkey);
    let vn = wide(name);
    let mut val: u32 = 0;
    let mut size: u32 = 4;
    let res = unsafe {
        RegGetValueW(
            HKEY_LOCAL_MACHINE,
            PCWSTR(sk.as_ptr()),
            PCWSTR(vn.as_ptr()),
            RRF_RT_REG_DWORD,
            None,
            Some(&mut val as *mut _ as *mut _),
            Some(&mut size),
        )
    };
    if res.is_ok() { Some(val) } else { None }
}

fn detect_gpu() -> (String, String) {
    let base = "SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}";
    for idx in 0..8 {
        let key = format!("{}\\{:04}", base, idx);
        let desc = read_hklm_sz(&key, "DriverDesc");
        if desc.is_empty() {
            continue;
        }
        let lower = desc.to_ascii_lowercase();
        if lower.contains("microsoft basic") || lower.contains("virtual") {
            continue;
        }
        let drv = read_hklm_sz(&key, "DriverVersion");
        let vram_bytes = read_hklm_u32(&key, "HardwareInformation.MemorySize")
            .map(|v| v as u64)
            .unwrap_or(0);
        let vram_gb = if vram_bytes >= 512 * 1024 * 1024 {
            format!("{} GB", ((vram_bytes as f64) / (1024.0 * 1024.0 * 1024.0)).round() as u64)
        } else {
            String::new()
        };
        let sub = match (vram_gb.is_empty(), drv.is_empty()) {
            (false, false) => format!("{}  ({})", vram_gb, drv),
            (false, true) => vram_gb,
            (true, false) => drv,
            (true, true) => "Graphics adapter".to_string(),
        };
        return (desc, sub);
    }
    ("Unknown GPU".to_string(), String::new())
}

fn detect_java() -> String {
    let managed = paths::java8_dir().join("bin").join("java.exe");
    if managed.exists() {
        return "JRE 8".to_string();
    }
    if let Ok(jh) = std::env::var("JAVA_HOME") {
        if Path::new(&jh).join("bin").join("java.exe").exists() {
            if jh.contains('8') || jh.contains("1.8") {
                return "JDK 8".to_string();
            }
            return "System".to_string();
        }
    }
    "Auto".to_string()
}

impl SysInfo {
    pub fn gather() -> Self {
        let cpu_name = read_hklm_sz("HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", "ProcessorNameString");
        let cpu = if cpu_name.is_empty() { "Unknown CPU".to_string() } else { cpu_name };
        let mhz = read_hklm_u32("HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", "~MHz");
        let threads = std::thread::available_parallelism().map(|n| n.get()).unwrap_or(1);
        let cpu_sub = match mhz {
            Some(m) => format!("{:.2} GHz  ({} threads, x64)", m as f32 / 1000.0, threads),
            None => format!("{} threads (x64)", threads),
        };

        let mut mem = MEMORYSTATUSEX {
            dwLength: std::mem::size_of::<MEMORYSTATUSEX>() as u32,
            ..Default::default()
        };
        let total_bytes = unsafe {
            if GlobalMemoryStatusEx(&mut mem).is_ok() { mem.ullTotalPhys } else { 8 * 1024 * 1024 * 1024 }
        };
        let ram_gb = ((total_bytes as f64) / (1024.0 * 1024.0 * 1024.0)).round().max(1.0) as u64;
        let ram_label = format!("{} GB System Memory", ram_gb);
        let (gpu, gpu_sub) = detect_gpu();

        Self {
            cpu,
            cpu_sub,
            ram_gb,
            ram_label,
            gpu,
            gpu_sub,
            java_label: detect_java(),
            locale: "en-US".to_string(),
        }
    }
}