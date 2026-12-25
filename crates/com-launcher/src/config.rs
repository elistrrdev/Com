use std::fs;

use com_shared::paths;
use serde::{Deserialize, Serialize};

#[derive(Clone, Debug, Serialize, Deserialize)]
#[serde(default)]
pub struct Settings {
    pub selected_version: String,
    pub show_advanced: bool,
    pub ram_mb: u32,
    pub preallocate: bool,
    pub res_width: u32,
    pub res_height: u32,
    pub fullscreen: bool,
    pub intel_perf_flag: bool,
    pub jvm_args: String,
    pub on_game_error: u8,
    pub on_game_crash: u8,
    pub pre_launch_cmd: String,
    pub wrapper_cmd: String,
    pub post_exit_cmd: String,
    pub on_game_launch: u8,
    pub on_game_close: u8,
    pub discord_rpc: u8,
    pub on_system_startup: u8,
    pub deep_link_behavior: u8,
    pub deep_link_version: u8,
    pub game_dir: String,
    pub downloads_dir: String,
    pub jre_dir: String,
}

impl Default for Settings {
    fn default() -> Self {
        Self {
            selected_version: "1.8.9".to_string(),
            show_advanced: false,
            ram_mb: 4096,
            preallocate: false,
            res_width: 854,
            res_height: 480,
            fullscreen: false,
            intel_perf_flag: true,
            jvm_args: String::new(),
            on_game_error: 0,
            on_game_crash: 0,
            pre_launch_cmd: String::new(),
            wrapper_cmd: String::new(),
            post_exit_cmd: String::new(),
            on_game_launch: 1,
            on_game_close: 1,
            discord_rpc: 0,
            on_system_startup: 2,
            deep_link_behavior: 0,
            deep_link_version: 0,
            game_dir: paths::game_dir().display().to_string(),
            downloads_dir: paths::downloads_dir().display().to_string(),
            jre_dir: paths::jre_dir().display().to_string(),
        }
    }
}

impl Settings {
    pub fn load() -> Self {
        let p = paths::config_dir().join("settings.json");
        if let Ok(text) = fs::read_to_string(p) {
            if let Ok(mut s) = serde_json::from_str::<Settings>(&text) {
                if s.selected_version != "1.7.10" && s.selected_version != "1.8.9" {
                    s.selected_version = "1.8.9".to_string();
                }
                s.ram_mb = s.ram_mb.clamp(512, 32768);
                return s;
            }
        }
        Self::default()
    }

    pub fn save(&self) {
        let dir = paths::config_dir();
        let _ = fs::create_dir_all(&dir);
        if let Ok(json) = serde_json::to_string_pretty(self) {
            let _ = fs::write(dir.join("settings.json"), json);
        }
    }

    pub fn reset_game(&mut self) {
        let def = Settings::default();
        self.ram_mb = def.ram_mb;
        self.preallocate = def.preallocate;
        self.res_width = def.res_width;
        self.res_height = def.res_height;
        self.fullscreen = def.fullscreen;
        self.intel_perf_flag = def.intel_perf_flag;
        self.jvm_args = def.jvm_args;
        self.on_game_error = def.on_game_error;
        self.on_game_crash = def.on_game_crash;
        self.pre_launch_cmd = def.pre_launch_cmd;
        self.wrapper_cmd = def.wrapper_cmd;
        self.post_exit_cmd = def.post_exit_cmd;
        self.save();
    }

    pub fn reset_launcher(&mut self) {
        let def = Settings::default();
        self.on_game_launch = def.on_game_launch;
        self.on_game_close = def.on_game_close;
        self.discord_rpc = def.discord_rpc;
        self.on_system_startup = def.on_system_startup;
        self.deep_link_behavior = def.deep_link_behavior;
        self.deep_link_version = def.deep_link_version;
        self.game_dir = def.game_dir;
        self.downloads_dir = def.downloads_dir;
        self.jre_dir = def.jre_dir;
        self.save();
    }
}

#[derive(Clone, Debug, Serialize, Deserialize)]
pub struct ServerEntry {
    pub name: String,
    pub address: String,
    #[serde(default)]
    pub online: Option<u32>,
}

pub fn load_servers() -> Vec<ServerEntry> {
    let p = paths::config_dir().join("servers.json");
    if let Ok(text) = fs::read_to_string(p) {
        if let Ok(list) = serde_json::from_str::<Vec<ServerEntry>>(&text) {
            return list;
        }
    }
    Vec::new()
}

pub fn save_servers(list: &[ServerEntry]) {
    let dir = paths::config_dir();
    let _ = fs::create_dir_all(&dir);
    if let Ok(json) = serde_json::to_string_pretty(list) {
        let _ = fs::write(dir.join("servers.json"), json);
    }
}