use std::fs;
use std::path::PathBuf;

use com_shared::{paths, zip};

use crate::http;

const AZUL_JRE8_API: &str =
    "https://api.azul.com/metadata/v1/zulu/packages/?java_version=8&os=windows&arch=x64&archive_type=zip&java_package_type=jre&latest=true&release_status=ga&javafx_bundled=false";
const ADOPTIUM_GH_API: &str =
    "https://api.github.com/repos/adoptium/temurin8-binaries/releases/latest";

pub fn managed_java_exe() -> PathBuf {
    paths::java8_dir().join("bin").join("java.exe")
}

fn resolve_azul_url() -> Result<String, String> {
    let (status, val) = http::get_json(AZUL_JRE8_API, None)?;
    if status != 200 {
        return Err(format!("Azul API HTTP {}", status));
    }
    let arr = val.as_array().ok_or("Azul API returned unexpected JSON")?;
    for item in arr {
        if let Some(url) = item.get("download_url").and_then(|v| v.as_str()) {
            if url.ends_with("win_x64.zip") {
                return Ok(url.to_string());
            }
        }
    }
    Err("No win_x64.zip found in Azul response".to_string())
}

fn resolve_adoptium_github_url() -> Result<String, String> {
    let (status, val) = http::get_json(ADOPTIUM_GH_API, None)?;
    if status != 200 {
        return Err(format!("Adoptium GitHub API HTTP {}", status));
    }
    let assets = val.get("assets").and_then(|v| v.as_array()).ok_or("Missing GitHub assets")?;
    for a in assets {
        let name = a.get("name").and_then(|v| v.as_str()).unwrap_or("");
        let url = a.get("browser_download_url").and_then(|v| v.as_str()).unwrap_or("");
        if name.starts_with("OpenJDK8U-jre_x64_windows_hotspot_") && name.ends_with(".zip") && !url.is_empty() {
            return Ok(url.to_string());
        }
    }
    Err("No Temurin JRE 8 x64 zip found on GitHub".to_string())
}

pub fn ensure_jre8(status: &dyn Fn(&str)) -> Result<PathBuf, String> {
    let exe = managed_java_exe();
    if exe.exists() {
        return Ok(exe);
    }
    status("Finding Java 8 x64 download...");
    let url = resolve_azul_url().or_else(|_| resolve_adoptium_github_url())?;
    status("Downloading managed Java 8...");
    let bytes = http::get_bytes(&url)?;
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