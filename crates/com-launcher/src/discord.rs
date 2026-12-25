use std::fs::{File, OpenOptions};
use std::io::Write;
use std::time::{SystemTime, UNIX_EPOCH};

use com_shared::version;
use serde_json::json;

pub struct DiscordRpc {
    pipe: Option<File>,
    start_ts: u64,
    mode: u8,
    last_state: String,
}

impl DiscordRpc {
    pub fn new(mode: u8) -> Self {
        let start_ts = SystemTime::now().duration_since(UNIX_EPOCH).map(|d| d.as_secs()).unwrap_or(0);
        Self {
            pipe: None,
            start_ts,
            mode,
            last_state: String::new(),
        }
    }

    pub fn set_mode(&mut self, mode: u8) {
        self.mode = mode;
        if mode != 0 {
            self.clear();
            self.pipe = None;
        } else {
            self.last_state.clear();
        }
    }

    fn connect(&mut self) -> bool {
        if self.pipe.is_some() {
            return true;
        }
        for i in 0..10 {
            let path = format!("\\\\.\\pipe\\discord-ipc-{}", i);
            if let Ok(mut f) = OpenOptions::new().read(true).write(true).open(&path) {
                let hs = json!({
                    "v": 1,
                    "client_id": version::DISCORD_CLIENT_ID
                });
                if Self::send_frame(&mut f, 0, &hs.to_string()).is_ok() {
                    self.pipe = Some(f);
                    return true;
                }
            }
        }
        false
    }

    fn send_frame(f: &mut File, opcode: u32, payload: &str) -> std::io::Result<()> {
        let bytes = payload.as_bytes();
        let mut buf = Vec::with_capacity(8 + bytes.len());
        buf.extend_from_slice(&opcode.to_le_bytes());
        buf.extend_from_slice(&(bytes.len() as u32).to_le_bytes());
        buf.extend_from_slice(bytes);
        f.write_all(&buf)?;
        f.flush()
    }

    pub fn update(&mut self, details: &str, state: &str) {
        if self.mode != 0 {
            return;
        }
        let sig = format!("{}|{}", details, state);
        if sig == self.last_state {
            return;
        }
        if !self.connect() {
            return;
        }
        let pid = std::process::id();
        let payload = json!({
            "cmd": "SET_ACTIVITY",
            "args": {
                "pid": pid,
                "activity": {
                    "details": details,
                    "state": state,
                    "timestamps": { "start": self.start_ts },
                    "assets": {
                        "large_image": "https://raw.githubusercontent.com/elistrrdev/Com/main/assets/logo-bg.png",
                        "large_text": format!("Com {}", version::APP_VERSION)
                    }
                }
            },
            "nonce": format!("{}", pid)
        });
        if let Some(f) = self.pipe.as_mut() {
            if Self::send_frame(f, 1, &payload.to_string()).is_ok() {
                self.last_state = sig;
            } else {
                self.pipe = None;
            }
        }
    }

    pub fn clear(&mut self) {
        if let Some(f) = self.pipe.as_mut() {
            let pid = std::process::id();
            let payload = json!({
                "cmd": "SET_ACTIVITY",
                "args": { "pid": pid },
                "nonce": format!("clear-{}", pid)
            });
            let _ = Self::send_frame(f, 1, &payload.to_string());
        }
        self.last_state.clear();
    }
}

impl Drop for DiscordRpc {
    fn drop(&mut self) {
        self.clear();
    }
}