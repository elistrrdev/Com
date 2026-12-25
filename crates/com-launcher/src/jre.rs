use std::fs;
use std::path::PathBuf;

use com_shared::{paths, zip};

use crate::http;

const ADOPTIUM_JRE8_URL: &str =
    "https://api.adoptium.net/v3/binary/latest/8/ga/windows/x64/jre/hotspot/normal/eclipse";

pub fn managed_java_exe() -> PathBuf {
    paths::java8_dir().join("bin").join("java.exe")
}

pub fn ensure_jre8(status: &dyn Fn(&str)) -> Result<PathBuf, String> {
    let exe = managed_java_exe();
    if exe.exists() {
        return Ok(exe);
    }
    status("Downloading managed Java 8 (Temurin JRE)...");
    let bytes = http::get_bytes(ADOPTIUM_JRE8_URL)?;
    status("Extracting Java 8 into %APPDATA%\\Com-Client\\jre\\java8...");
    let dest = paths::java8_dir();
    let _ = fs::remove_dir_all(&dest);
    zip::extract_all_strip_top(&bytes, &dest).map_err(|e| format!("JRE extract failed: {}", e))?;
    if exe.exists() {
        Ok(exe)
    } else {
        Err("Downloaded JRE 8 archive did not contain bin\\java.exe".to_string())
    }
}