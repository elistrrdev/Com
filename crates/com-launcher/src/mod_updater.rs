use std::collections::HashMap;
use std::env;
use std::fs;
use std::io::Read;
use std::path::{Path, PathBuf};

use com_shared::{paths, version};
use serde::{Deserialize, Serialize};

use crate::http;
use crate::updater;

#[derive(Debug, Clone, Default, Serialize, Deserialize)]
struct ModState {
    #[serde(default)]
    installed_tags: HashMap<String, String>,
    #[serde(default)]
    optimizer_tags: HashMap<String, String>,
}

fn state_path() -> PathBuf {
    paths::config_dir().join("mod_state.json")
}

fn load_state() -> ModState {
    let Ok(raw) = fs::read_to_string(state_path()) else {
        return ModState::default();
    };
    serde_json::from_str(&raw).unwrap_or_default()
}

fn save_state(state: &ModState) {
    let p = state_path();
    if let Some(parent) = p.parent() {
        let _ = fs::create_dir_all(parent);
    }
    if let Ok(json) = serde_json::to_string_pretty(state) {
        let _ = fs::write(p, json);
    }
}

pub fn mod_jar_path(version_id: &str) -> PathBuf {
    paths::core_dir()
        .join(version_id)
        .join(format!("Com-Mod-{}.jar", version_id))
}

pub fn optimizer_jar_path(version_id: &str) -> PathBuf {
    paths::core_dir()
        .join(version_id)
        .join(format!("Com-Optimizer-{}.jar", version_id))
}

fn is_valid_jar_file(path: &Path) -> bool {
    let Ok(mut file) = fs::File::open(path) else {
        return false;
    };
    let Ok(meta) = file.metadata() else {
        return false;
    };
    if !meta.is_file() || meta.len() <= 22 {
        return false;
    }
    let mut header = [0u8; 4];
    file.read_exact(&mut header).is_ok()
        && header[0] == b'P'
        && header[1] == b'K'
        && header[2] == 0x03
        && header[3] == 0x04
}

fn find_local_dev_mod_jar(version_id: &str) -> Option<PathBuf> {
    if updater::is_installed_copy() {
        return None;
    }
    let exe = env::current_exe().ok()?;
    let target_name = format!("Com-Mod-{}.jar", version_id);
    for ancestor in exe.ancestors().skip(1).take(4) {
        let candidate = ancestor.join("mod").join("builds").join(&target_name);
        if is_valid_jar_file(&candidate) {
            return Some(candidate);
        }
    }
    None
}

fn find_local_dev_optimizer_jar(version_id: &str) -> Option<PathBuf> {
    if updater::is_installed_copy() {
        return None;
    }
    let exe = env::current_exe().ok()?;
    let target_name = format!("Com-Optimizer-{}.jar", version_id);
    for ancestor in exe.ancestors().skip(1).take(4) {
        let candidate = ancestor.join("optimizer").join("builds").join(&target_name);
        if is_valid_jar_file(&candidate) {
            return Some(candidate);
        }
    }
    None
}

pub fn read_installed_tag(version_id: &str) -> Option<String> {
    if find_local_dev_mod_jar(version_id).is_some() {
        return None;
    }
    load_state().installed_tags.get(version_id).cloned()
}

pub fn read_installed_optimizer_tag(version_id: &str) -> Option<String> {
    if find_local_dev_optimizer_jar(version_id).is_some() {
        return None;
    }
    load_state().optimizer_tags.get(version_id).cloned()
}

fn find_latest_release_asset(api_url: &str, target_asset: &str) -> Option<(String, String)> {
    let (status, val) = http::get_json(api_url, None).ok()?;
    if status != 200 {
        return None;
    }
    let releases = val.as_array()?;
    let mut best: Option<(String, String)> = None;
    for rel in releases {
        if rel.get("draft").and_then(|v| v.as_bool()).unwrap_or(false) {
            continue;
        }
        let Some(tag) = rel.get("tag_name").and_then(|v| v.as_str()) else {
            continue;
        };
        if version::parse_release_version(tag).is_none() {
            continue;
        }
        let Some(assets) = rel.get("assets").and_then(|v| v.as_array()) else {
            continue;
        };
        for a in assets {
            let name = a.get("name").and_then(|v| v.as_str()).unwrap_or("");
            let url = a
                .get("browser_download_url")
                .and_then(|v| v.as_str())
                .unwrap_or("");
            if name.eq_ignore_ascii_case(&target_asset) && !url.is_empty() {
                match &best {
                    Some((cur_tag, _)) if !version::is_newer_tag(cur_tag, tag) => {}
                    _ => best = Some((tag.to_string(), url.to_string())),
                }
            }
        }
    }
    best
}

fn is_valid_jar(bytes: &[u8]) -> bool {
    bytes.len() > 22 && bytes[0] == b'P' && bytes[1] == b'K' && bytes[2] == 0x03 && bytes[3] == 0x04
}

pub fn ensure_com_mod(version_id: &str, send_status: &dyn Fn(&str)) -> Option<PathBuf> {
    if version_id != "1.8.9" && version_id != "1.7.10" {
        return None;
    }
    if let Some(local_jar) = find_local_dev_mod_jar(version_id) {
        send_status(&format!("Using local Com-Mod {} build...", version_id));
        return Some(local_jar);
    }
    let target = mod_jar_path(version_id);
    let cached_exists = target.is_file();
    let mut state = load_state();
    let current_tag = state.installed_tags.get(version_id).cloned();

    send_status(&format!("Checking Com-Mod {} updates...", version_id));
    let asset_name = format!("Com-Mod-{}.jar", version_id);
    if let Some((latest_tag, url)) = find_latest_release_asset(version::MOD_RELEASES_API_URL, &asset_name) {
        let needs_download = match &current_tag {
            Some(cur) if cached_exists => version::is_newer_tag(cur, &latest_tag),
            _ => true,
        };
        if needs_download {
            send_status(&format!("Updating Com-Mod {} ({})...", version_id, latest_tag));
            if let Ok(bytes) = http::get_bytes(&url) {
                if is_valid_jar(&bytes) {
                    if let Some(parent) = target.parent() {
                        let _ = fs::create_dir_all(parent);
                    }
                    let tmp = target.with_extension("jar.tmp");
                    if fs::write(&tmp, &bytes).is_ok() {
                        if target.exists() {
                            let _ = fs::remove_file(&target);
                        }
                        if fs::rename(&tmp, &target).is_ok() {
                            state.installed_tags.insert(version_id.to_string(), latest_tag);
                            save_state(&state);
                            return Some(target);
                        }
                        let _ = fs::remove_file(&tmp);
                    }
                }
            }
        }
    }

    if target.is_file() {
        Some(target)
    } else {
        None
    }
}

pub fn ensure_com_optimizer(version_id: &str, send_status: &dyn Fn(&str)) -> Option<PathBuf> {
    if version_id != "1.8.9" && version_id != "1.7.10" {
        return None;
    }
    if let Some(local_jar) = find_local_dev_optimizer_jar(version_id) {
        send_status(&format!("Using local Com-Optimizer {} build...", version_id));
        return Some(local_jar);
    }
    let target = optimizer_jar_path(version_id);
    let cached_exists = target.is_file();
    let mut state = load_state();
    let current_tag = state.optimizer_tags.get(version_id).cloned();

    send_status(&format!("Checking Com-Optimizer {} updates...", version_id));
    let asset_name = format!("Com-Optimizer-{}.jar", version_id);
    if let Some((latest_tag, url)) = find_latest_release_asset(version::OPTIMIZER_RELEASES_API_URL, &asset_name) {
        let needs_download = match &current_tag {
            Some(cur) if cached_exists => version::is_newer_tag(cur, &latest_tag),
            _ => true,
        };
        if needs_download {
            send_status(&format!("Updating Com-Optimizer {} ({})...", version_id, latest_tag));
            if let Ok(bytes) = http::get_bytes(&url) {
                if is_valid_jar(&bytes) {
                    if let Some(parent) = target.parent() {
                        let _ = fs::create_dir_all(parent);
                    }
                    let tmp = target.with_extension("jar.tmp");
                    if fs::write(&tmp, &bytes).is_ok() {
                        if target.exists() {
                            let _ = fs::remove_file(&target);
                        }
                        if fs::rename(&tmp, &target).is_ok() {
                            state.optimizer_tags.insert(version_id.to_string(), latest_tag);
                            save_state(&state);
                            return Some(target);
                        }
                        let _ = fs::remove_file(&tmp);
                    }
                }
            }
        }
    }

    if target.is_file() {
        Some(target)
    } else {
        None
    }
}