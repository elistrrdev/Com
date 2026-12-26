use std::fs;
use std::os::windows::process::CommandExt;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::sync::mpsc::Sender;
use std::thread;

use com_shared::{paths, version, zip};
use serde_json::Value;

use crate::accounts::Account;
use crate::config::Settings;
use crate::http;
use crate::jre;
use crate::mod_updater;
use crate::sha;
use crate::servers::split_host_port;
use crate::ui::HeroState;
use crate::updater;
use crate::AppEvent;

const MANIFEST_URL: &str = "https://piston-meta.mojang.com/mc/game/version_manifest_v2.json";

fn rule_allows_windows(rules: Option<&Value>) -> bool {
    let Some(arr) = rules.and_then(|v| v.as_array()) else {
        return true;
    };
    let mut allow = false;
    for r in arr {
        let action = r.get("action").and_then(|v| v.as_str()).unwrap_or("disallow");
        let os_name = r.get("os").and_then(|o| o.get("name")).and_then(|v| v.as_str());
        let matches = match os_name {
            None => true,
            Some("windows") => true,
            _ => false,
        };
        if matches {
            allow = action == "allow";
        }
    }
    allow
}

fn find_debug_dir() -> Option<PathBuf> {
    if updater::is_installed_copy() {
        return None;
    }
    let exe = std::env::current_exe().ok()?;
    for ancestor in exe.ancestors().skip(1).take(4) {
        if ancestor.join("mod").is_dir() && ancestor.join("builds").is_dir() {
            let dbg = ancestor.join("debugging");
            let _ = fs::create_dir_all(&dbg);
            return Some(dbg);
        }
    }
    None
}

fn ensure_file(path: &Path, url: &str, expected_sha1: Option<&str>) -> Result<(), String> {
    if path.exists() {
        if let Some(h) = expected_sha1 {
            if let Ok(cur) = fs::read(path) {
                if sha::sha1_hex(&cur).eq_ignore_ascii_case(h) {
                    return Ok(());
                }
            }
        } else {
            return Ok(());
        }
    }
    let bytes = http::get_bytes(url)?;
    if let Some(h) = expected_sha1 {
        let got = sha::sha1_hex(&bytes);
        if !got.eq_ignore_ascii_case(h) {
            return Err(format!("SHA-1 mismatch for {}", path.display()));
        }
    }
    if let Some(parent) = path.parent() {
        fs::create_dir_all(parent).map_err(|e| e.to_string())?;
    }
    fs::write(path, bytes).map_err(|e| e.to_string())
}

fn run_custom_cmd(cmd: &str, ver: &str, game_dir: &str) {
    let trimmed = cmd.trim();
    if trimmed.is_empty() {
        return;
    }
    let _ = Command::new("cmd")
        .args(["/C", trimmed])
        .env("INST_ID", ver)
        .env("INST_DIR", game_dir)
        .env("INST_NAME", format!("Com {}", ver))
        .status();
}

pub fn spawn_launch(
    version_id: String,
    settings: Settings,
    account: Account,
    server_addr: Option<String>,
    tx: Sender<AppEvent>,
) {
    thread::spawn(move || {
        let send_status = |s: &str| {
            let _ = tx.send(AppEvent::Status(s.to_string()));
        };

        if let Err(e) = paths::ensure_data_layout() {
            let _ = tx.send(AppEvent::GameState { state: HeroState::Error, message: format!("Data folder error: {}", e) });
            return;
        }

        let account = if !account.refresh_token.is_empty() {
            send_status("Refreshing Microsoft session...");
            match crate::accounts::refresh_account(&account) {
                Ok(fresh) => {
                    let _ = tx.send(AppEvent::MsTokenRefreshed(fresh.clone()));
                    fresh
                }
                Err(e) => {
                    let _ = tx.send(AppEvent::Toast("Session expired".to_string(), e.clone()));
                    let _ = tx.send(AppEvent::GameState { state: HeroState::Error, message: e });
                    return;
                }
            }
        } else {
            account
        };

        let java_exe = match jre::ensure_jre8(&send_status) {
            Ok(p) => p,
            Err(e) => {
                let _ = tx.send(AppEvent::Toast("Java 8 error".to_string(), e.clone()));
                let _ = tx.send(AppEvent::GameState { state: HeroState::Error, message: e });
                return;
            }
        };

        send_status(&format!("Fetching manifest for {}...", version_id));
        let (_, manifest) = match http::get_json(MANIFEST_URL, None) {
            Ok(v) => v,
            Err(e) => {
                let _ = tx.send(AppEvent::GameState { state: HeroState::Error, message: e });
                return;
            }
        };
        let ver_url = manifest
            .get("versions")
            .and_then(|v| v.as_array())
            .and_then(|arr| arr.iter().find(|e| e.get("id").and_then(|x| x.as_str()) == Some(&version_id)))
            .and_then(|e| e.get("url").and_then(|x| x.as_str()))
            .map(|s| s.to_string());
        let Some(ver_url) = ver_url else {
            let _ = tx.send(AppEvent::GameState { state: HeroState::Error, message: format!("Version {} not found in Mojang manifest.", version_id) });
            return;
        };

        let ver_dir = paths::versions_dir().join(&version_id);
        let ver_json_path = ver_dir.join(format!("{}.json", version_id));
        let ver_json: Value = match http::get_json(&ver_url, None) {
            Ok((_, v)) => {
                if let Ok(s) = serde_json::to_string_pretty(&v) {
                    let _ = fs::write(&ver_json_path, s);
                }
                v
            }
            Err(_) => {
                let Ok(txt) = fs::read_to_string(&ver_json_path) else {
                    let _ = tx.send(AppEvent::GameState { state: HeroState::Error, message: "Could not download version metadata.".to_string() });
                    return;
                };
                serde_json::from_str(&txt).unwrap_or(Value::Null)
            }
        };

        let client_dl = ver_json.get("downloads").and_then(|d| d.get("client"));
        let client_jar = ver_dir.join(format!("{}.jar", version_id));
        if let Some(url) = client_dl.and_then(|c| c.get("url")).and_then(|v| v.as_str()) {
            let sha1 = client_dl.and_then(|c| c.get("sha1")).and_then(|v| v.as_str());
            send_status(&format!("Verifying Minecraft {} jar...", version_id));
            if let Err(e) = ensure_file(&client_jar, url, sha1) {
                let _ = tx.send(AppEvent::GameState { state: HeroState::Error, message: e });
                return;
            }
        }

        let natives_dir = ver_dir.join("natives");
        let _ = fs::create_dir_all(&natives_dir);
        let libs_dir = paths::libraries_dir();
        let mut classpath: Vec<PathBuf> = Vec::new();

        if let Some(libs) = ver_json.get("libraries").and_then(|v| v.as_array()) {
            let total = libs.len();
            for (idx, lib) in libs.iter().enumerate() {
                if !rule_allows_windows(lib.get("rules")) {
                    continue;
                }
                if idx % 5 == 0 {
                    send_status(&format!("Checking libraries {}/{}...", idx + 1, total));
                }
                if let Some(art) = lib.get("downloads").and_then(|d| d.get("artifact")) {
                    let rel = art.get("path").and_then(|v| v.as_str()).unwrap_or("");
                    let url = art.get("url").and_then(|v| v.as_str()).unwrap_or("");
                    let h = art.get("sha1").and_then(|v| v.as_str());
                    if !rel.is_empty() && !url.is_empty() {
                        let p = libs_dir.join(rel.replace('/', "\\"));
                        if let Err(e) = ensure_file(&p, url, h) {
                            let _ = tx.send(AppEvent::GameState { state: HeroState::Error, message: e });
                            return;
                        }
                        classpath.push(p);
                    }
                }
                if let Some(nat_key) = lib.get("natives").and_then(|n| n.get("windows")).and_then(|v| v.as_str()) {
                    let key = nat_key.replace("${arch}", "64");
                    if let Some(clf) = lib.get("downloads").and_then(|d| d.get("classifiers")).and_then(|c| c.get(&key)) {
                        let rel = clf.get("path").and_then(|v| v.as_str()).unwrap_or("");
                        let url = clf.get("url").and_then(|v| v.as_str()).unwrap_or("");
                        let h = clf.get("sha1").and_then(|v| v.as_str());
                        if !rel.is_empty() && !url.is_empty() {
                            let p = libs_dir.join(rel.replace('/', "\\"));
                            if ensure_file(&p, url, h).is_ok() {
                                if let Ok(data) = fs::read(&p) {
                                    let _ = zip::extract_zip(&data, &natives_dir, |name| {
                                        if name.starts_with("META-INF/") || name.ends_with('/') {
                                            None
                                        } else {
                                            Some(PathBuf::from(name))
                                        }
                                    });
                                }
                            }
                        }
                    }
                }
            }
        }
        classpath.push(client_jar);

        let asset_idx_id = ver_json.get("assetIndex").and_then(|a| a.get("id")).and_then(|v| v.as_str()).unwrap_or(&version_id).to_string();
        if let Some(ai) = ver_json.get("assetIndex") {
            let url = ai.get("url").and_then(|v| v.as_str()).unwrap_or("");
            let h = ai.get("sha1").and_then(|v| v.as_str());
            let idx_path = paths::assets_dir().join("indexes").join(format!("{}.json", asset_idx_id));
            if !url.is_empty() {
                send_status("Downloading asset index...");
                if ensure_file(&idx_path, url, h).is_ok() {
                    if let Ok(raw) = fs::read_to_string(&idx_path) {
                        if let Ok(idx_json) = serde_json::from_str::<Value>(&raw) {
                            if let Some(objs) = idx_json.get("objects").and_then(|o| o.as_object()) {
                                let total = objs.len();
                                for (i, (_, entry)) in objs.iter().enumerate() {
                                    let hash = entry.get("hash").and_then(|v| v.as_str()).unwrap_or("");
                                    if hash.len() < 2 {
                                        continue;
                                    }
                                    let prefix = &hash[..2];
                                    let obj_path = paths::assets_dir().join("objects").join(prefix).join(hash);
                                    if !obj_path.exists() {
                                        if i % 15 == 0 {
                                            send_status(&format!("Downloading assets {}/{}...", i + 1, total));
                                        }
                                        let obj_url = format!("https://resources.download.minecraft.net/{}/{}", prefix, hash);
                                        let _ = ensure_file(&obj_path, &obj_url, Some(hash));
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        let com_mod_jar = mod_updater::ensure_com_mod(&version_id, &send_status);
        let optimizer_jar = mod_updater::ensure_com_optimizer(&version_id, &send_status);
        let com_tweaker = match version_id.as_str() {
            "1.8.9" => Some("dev.elistrr.com.v1_8_9.ComTweaker"),
            "1.7.10" => Some("dev.elistrr.com.v1_7_10.ComTweaker"),
            _ => None,
        };
        let optimizer_tweaker = match version_id.as_str() {
            "1.8.9" => Some("dev.elistrr.optimizer.v1_8_9.OptimizerTweaker"),
            "1.7.10" => Some("dev.elistrr.optimizer.v1_7_10.OptimizerTweaker"),
            _ => None,
        };
        let use_launchwrapper = (com_mod_jar.is_some() && com_tweaker.is_some())
            || (optimizer_jar.is_some() && optimizer_tweaker.is_some());

        let mut main_class = ver_json.get("mainClass").and_then(|v| v.as_str()).unwrap_or("net.minecraft.client.main.Main").to_string();
        let mut tweaks: Vec<String> = Vec::new();
        if use_launchwrapper {
            let lw_path = libs_dir.join(version::LAUNCHWRAPPER_REL_PATH);
            send_status("Checking LaunchWrapper...");
            if ensure_file(&lw_path, version::LAUNCHWRAPPER_URL, Some(version::LAUNCHWRAPPER_SHA1)).is_ok() {
                if !classpath.iter().any(|p| p == &lw_path) {
                    classpath.insert(0, lw_path);
                }
                if let Some(opt_jar) = &optimizer_jar {
                    classpath.insert(0, opt_jar.clone());
                }
                if let Some(jar) = &com_mod_jar {
                    classpath.insert(0, jar.clone());
                    if let Some(tc) = com_tweaker {
                        tweaks.push(tc.to_string());
                    }
                }
                if optimizer_jar.is_some() {
                    if let Some(tc) = optimizer_tweaker {
                        tweaks.push(tc.to_string());
                    }
                }
                main_class = "net.minecraft.launchwrapper.Launch".to_string();
            }
        }
        if version_id == "1.7.10" {
            let jna_path = libs_dir.join("net").join("java").join("dev").join("jna").join("jna").join("3.4.0").join("jna-3.4.0.jar");
            if jna_path.exists() && !classpath.iter().any(|p| p == &jna_path) {
                classpath.push(jna_path);
            }
        }

        let mc_args_tmpl = ver_json.get("minecraftArguments").and_then(|v| v.as_str()).unwrap_or("");
        let game_dir = if settings.game_dir.trim().is_empty() {
            paths::game_dir().display().to_string()
        } else {
            settings.game_dir.clone()
        };
        let _ = fs::create_dir_all(&game_dir);

        run_custom_cmd(&settings.pre_launch_cmd, &version_id, &game_dir);

        let cp = classpath.iter().map(|p| p.display().to_string()).collect::<Vec<_>>().join(";");
        let mut jvm: Vec<String> = Vec::new();
        jvm.push(format!("-Xmx{}M", settings.ram_mb.max(512)));
        if settings.preallocate {
            jvm.push(format!("-Xms{}M", settings.ram_mb.max(512)));
        }
        if settings.intel_perf_flag {
            jvm.push("-XX:+UseG1GC".to_string());
        }
        for tok in settings.jvm_args.split_whitespace() {
            jvm.push(tok.to_string());
        }
        jvm.push(format!("-Dcom.launcher.version={}", version::APP_VERSION));
        jvm.push(format!("-Dcom.mc.version={}", version_id));
        if settings.fullscreen && com_mod_jar.is_some() {
            jvm.push("-Dorg.lwjgl.opengl.Window.undecorated=true".to_string());
        }
        if let Some(tag) = mod_updater::read_installed_tag(&version_id) {
            jvm.push(format!("-Dcom.mod.version={}", tag));
        }
        if let Some(tag) = mod_updater::read_installed_optimizer_tag(&version_id) {
            jvm.push(format!("-Dcom.optimizer.version={}", tag));
        }
        jvm.push(format!("-Dcom.account.name={}", account.username));
        jvm.push(format!("-Dcom.account.uuid={}", account.uuid));
        let avatar_file = paths::avatars_dir().join(format!("{}.bgra", account.uuid));
        if avatar_file.is_file() {
            jvm.push(format!("-Dcom.avatar.path={}", avatar_file.display()));
        }
        let debug_dir = find_debug_dir();
        if let Some(ref dbg) = debug_dir {
            jvm.push(format!("-Dcom.debug.log={}", dbg.join(format!("com-mod-{}.log", version_id)).display()));
            jvm.push(format!("-Dcom.optimizer.log={}", dbg.join(format!("com-optimizer-{}.log", version_id)).display()));
        }
        jvm.push(format!("-Djava.library.path={}", natives_dir.display()));
        jvm.push("-cp".to_string());
        jvm.push(cp);
        jvm.push(main_class);

        let filled_args = mc_args_tmpl
            .replace("${auth_player_name}", &account.username)
            .replace("${version_name}", &version_id)
            .replace("${game_directory}", &game_dir)
            .replace("${assets_root}", &paths::assets_dir().display().to_string())
            .replace("${assets_index_name}", &asset_idx_id)
            .replace("${auth_uuid}", &account.uuid)
            .replace("${auth_access_token}", &account.access_token)
            .replace("${user_properties}", "{}")
            .replace("${user_type}", "msa");
        for tok in filled_args.split_whitespace() {
            jvm.push(tok.to_string());
        }
        for tc in tweaks {
            jvm.push("--tweakClass".to_string());
            jvm.push(tc);
        }
        if settings.fullscreen {
            if com_mod_jar.is_some() {
                let sw = unsafe { windows::Win32::UI::WindowsAndMessaging::GetSystemMetrics(windows::Win32::UI::WindowsAndMessaging::SM_CXSCREEN) }.max(640);
                let sh = unsafe { windows::Win32::UI::WindowsAndMessaging::GetSystemMetrics(windows::Win32::UI::WindowsAndMessaging::SM_CYSCREEN) }.max(480);
                jvm.push("--width".to_string());
                jvm.push(sw.to_string());
                jvm.push("--height".to_string());
                jvm.push(sh.to_string());
            } else {
                jvm.push("--fullscreen".to_string());
            }
        } else {
            jvm.push("--width".to_string());
            jvm.push(settings.res_width.max(320).to_string());
            jvm.push("--height".to_string());
            jvm.push(settings.res_height.max(240).to_string());
        }
        if let Some(addr) = server_addr {
            let (host, port) = split_host_port(&addr);
            jvm.push("--server".to_string());
            jvm.push(host);
            jvm.push("--port".to_string());
            jvm.push(port.to_string());
        }

        send_status(&format!("Launching Minecraft {}...", version_id));
        let launch_java = {
            let javaw = java_exe.with_file_name("javaw.exe");
            if javaw.is_file() { javaw } else { java_exe.clone() }
        };
        let mut cmd = if !settings.wrapper_cmd.trim().is_empty() {
            let mut c = Command::new(settings.wrapper_cmd.trim());
            c.arg(&launch_java);
            c
        } else {
            Command::new(&launch_java)
        };
        cmd.args(&jvm)
            .current_dir(&game_dir)
            .stdin(Stdio::null())
            .creation_flags(0x0800_0000);
        if let Some(ref dbg) = debug_dir {
            let mc_log = dbg.join(format!("mc-{}.log", version_id));
            match fs::File::create(&mc_log) {
                Ok(out) => match out.try_clone() {
                    Ok(err) => {
                        cmd.stdout(Stdio::from(out)).stderr(Stdio::from(err));
                    }
                    Err(_) => {
                        cmd.stdout(Stdio::from(out)).stderr(Stdio::null());
                    }
                },
                Err(_) => {
                    cmd.stdout(Stdio::null()).stderr(Stdio::null());
                }
            }
        } else {
            cmd.stdout(Stdio::null()).stderr(Stdio::null());
        }

        match cmd.spawn() {
            Ok(mut child) => {
                let _ = tx.send(AppEvent::GameState { state: HeroState::Running, message: format!("Running Minecraft {}", version_id) });
                let status = child.wait();
                run_custom_cmd(&settings.post_exit_cmd, &version_id, &game_dir);
                let (next_state, msg) = match status {
                    Ok(s) if s.success() => (HeroState::Idle, "Launch game to view details.".to_string()),
                    Ok(s) => (HeroState::Crashed, format!("Minecraft exited with code {:?}.", s.code())),
                    Err(e) => (HeroState::Crashed, format!("Minecraft wait error: {}", e)),
                };
                let _ = tx.send(AppEvent::GameState { state: next_state, message: msg });
            }
            Err(e) => {
                let _ = tx.send(AppEvent::GameState { state: HeroState::Error, message: format!("Failed to start Java: {}", e) });
            }
        }
    });
}