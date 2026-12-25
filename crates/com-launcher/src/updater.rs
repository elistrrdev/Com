use std::env;
use std::fs;
use std::path::Path;
use std::sync::mpsc::Sender;
use std::thread;

use com_shared::{paths, version};
use windows::core::PCWSTR;
use windows::Win32::System::Registry::{RegGetValueW, HKEY_LOCAL_MACHINE, RRF_RT_REG_SZ, RRF_SUBKEY_WOW6464KEY};
use windows::Win32::UI::Shell::ShellExecuteW;
use windows::Win32::UI::WindowsAndMessaging::SW_SHOW;

use crate::http;
use crate::win::wide;
use crate::AppEvent;

pub fn is_installed_copy() -> bool {
    let sk = wide(version::APP_REG_KEY);
    let vn = wide("InstallPath");
    let mut buf = vec![0u16; 520];
    let mut size = (buf.len() * 2) as u32;
    let res = unsafe {
        RegGetValueW(
            HKEY_LOCAL_MACHINE,
            PCWSTR(sk.as_ptr()),
            PCWSTR(vn.as_ptr()),
            RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY,
            None,
            Some(buf.as_mut_ptr() as *mut _),
            Some(&mut size),
        )
    };
    if res.is_err() || size < 2 {
        return false;
    }
    let len = (size as usize / 2).saturating_sub(1);
    let install_dir = String::from_utf16_lossy(&buf[..len]);
    let Ok(exe) = env::current_exe() else {
        return false;
    };
    let Some(parent) = exe.parent() else {
        return false;
    };
    parent.to_string_lossy().eq_ignore_ascii_case(Path::new(&install_dir).to_string_lossy().as_ref())
}

pub fn spawn_check(tx: Sender<AppEvent>) {
    if !is_installed_copy() {
        return;
    }
    thread::spawn(move || {
        let Ok((status, val)) = http::get_json(version::RELEASES_API_URL, None) else {
            return;
        };
        if status != 200 {
            return;
        }
        let Some(releases) = val.as_array() else {
            return;
        };
        let mut best: Option<(String, String)> = None;
        for rel in releases {
            if rel.get("draft").and_then(|v| v.as_bool()).unwrap_or(false) {
                continue;
            }
            let Some(tag) = rel.get("tag_name").and_then(|v| v.as_str()) else {
                continue;
            };
            if !version::is_newer_tag(version::APP_VERSION, tag) {
                continue;
            }
            if let Some(assets) = rel.get("assets").and_then(|v| v.as_array()) {
                for a in assets {
                    let name = a.get("name").and_then(|v| v.as_str()).unwrap_or("");
                    let url = a.get("browser_download_url").and_then(|v| v.as_str()).unwrap_or("");
                    if name.eq_ignore_ascii_case(version::INSTALLER_NAME) && !url.is_empty() {
                        match &best {
                            Some((cur_tag, _)) if !version::is_newer_tag(cur_tag, tag) => {}
                            _ => best = Some((tag.to_string(), url.to_string())),
                        }
                    }
                }
            }
        }
        let Some((tag, url)) = best else {
            return;
        };
        let _ = tx.send(AppEvent::Toast("Update found".to_string(), format!("Downloading Com {}...", tag)));
        let Ok(bytes) = http::get_bytes(&url) else {
            return;
        };
        let tmp = paths::temp_dir();
        let _ = fs::create_dir_all(&tmp);
        let setup_path = tmp.join(format!("Com-Update-{}.exe", tag));
        if fs::write(&setup_path, bytes).is_err() {
            return;
        }
        let pid = std::process::id();
        let op = wide("runas");
        let file = wide(&setup_path.display().to_string());
        let args = wide(&format!("/update {}", pid));
        let _ = tx.send(AppEvent::UpdateStarting(tag));
        unsafe {
            ShellExecuteW(
                windows::Win32::Foundation::HWND::default(),
                PCWSTR(op.as_ptr()),
                PCWSTR(file.as_ptr()),
                PCWSTR(args.as_ptr()),
                None,
                SW_SHOW,
            );
        }
    });
}