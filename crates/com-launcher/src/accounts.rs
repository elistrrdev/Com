use std::fs;
use std::sync::mpsc::Sender;
use std::thread;
use std::time::Duration;

use com_shared::{paths, version};
use serde::{Deserialize, Serialize};
use serde_json::json;
use windows::Win32::Foundation::LocalFree;
use windows::Win32::Security::Cryptography::{
    CryptProtectData, CryptUnprotectData, CRYPT_INTEGER_BLOB, CRYPTPROTECT_UI_FORBIDDEN,
};

use crate::http;
use crate::AppEvent;

#[derive(Clone, Debug, Serialize, Deserialize)]
pub struct Account {
    pub username: String,
    pub uuid: String,
    pub access_token: String,
    pub refresh_token: String,
}

#[derive(Clone, Debug, Default, Serialize, Deserialize)]
pub struct AccountsStore {
    pub selected: Option<usize>,
    pub accounts: Vec<Account>,
}

fn dpapi_protect(data: &[u8]) -> Option<Vec<u8>> {
    unsafe {
        let mut inp = CRYPT_INTEGER_BLOB {
            cbData: data.len() as u32,
            pbData: data.as_ptr() as *mut u8,
        };
        let mut out = CRYPT_INTEGER_BLOB::default();
        if CryptProtectData(&mut inp, None, None, None, None, CRYPTPROTECT_UI_FORBIDDEN, &mut out).is_err() {
            return None;
        }
        let slice = std::slice::from_raw_parts(out.pbData, out.cbData as usize).to_vec();
        let _ = LocalFree(windows::Win32::Foundation::HLOCAL(out.pbData as *mut _));
        Some(slice)
    }
}

fn dpapi_unprotect(data: &[u8]) -> Option<Vec<u8>> {
    unsafe {
        let mut inp = CRYPT_INTEGER_BLOB {
            cbData: data.len() as u32,
            pbData: data.as_ptr() as *mut u8,
        };
        let mut out = CRYPT_INTEGER_BLOB::default();
        if CryptUnprotectData(&mut inp, None, None, None, None, CRYPTPROTECT_UI_FORBIDDEN, &mut out).is_err() {
            return None;
        }
        let slice = std::slice::from_raw_parts(out.pbData, out.cbData as usize).to_vec();
        let _ = LocalFree(windows::Win32::Foundation::HLOCAL(out.pbData as *mut _));
        Some(slice)
    }
}

impl AccountsStore {
    pub fn load() -> Self {
        let p = paths::config_dir().join("accounts.dat");
        let Ok(enc) = fs::read(p) else { return Self::default() };
        let Some(dec) = dpapi_unprotect(&enc) else { return Self::default() };
        serde_json::from_slice(&dec).unwrap_or_default()
    }

    pub fn save(&self) {
        let dir = paths::config_dir();
        let _ = fs::create_dir_all(&dir);
        if let Ok(raw) = serde_json::to_vec(self) {
            if let Some(enc) = dpapi_protect(&raw) {
                let _ = fs::write(dir.join("accounts.dat"), enc);
            }
        }
    }

    pub fn active(&self) -> Option<&Account> {
        let idx = self.selected?;
        self.accounts.get(idx)
    }
}

fn ms_client_id() -> String {
    let p = paths::config_dir().join("auth.json");
    if let Ok(txt) = fs::read_to_string(p) {
        if let Ok(v) = serde_json::from_str::<serde_json::Value>(&txt) {
            if let Some(id) = v.get("client_id").and_then(|x| x.as_str()) {
                if !id.trim().is_empty() {
                    return id.trim().to_string();
                }
            }
        }
    }
    version::DEFAULT_MS_CLIENT_ID.to_string()
}

fn exchange_ms_token_for_mc(ms_access_token: &str, refresh_token: String) -> Result<Account, String> {
    let xbl_body = json!({
        "Properties": {
            "AuthMethod": "RPS",
            "SiteName": "user.auth.xboxlive.com",
            "RpsTicket": format!("d={}", ms_access_token)
        },
        "RelyingParty": "http://auth.xboxlive.com",
        "TokenType": "JWT"
    });
    let (xs, xbl) = http::post_json("https://user.auth.xboxlive.com/user/authenticate", &xbl_body)?;
    if xs != 200 {
        return Err(format!("Xbox Live auth failed (HTTP {})", xs));
    }
    let xbl_token = xbl.get("Token").and_then(|v| v.as_str()).ok_or("Missing Xbox token")?;
    let uhs = xbl
        .get("DisplayClaims")
        .and_then(|v| v.get("xui"))
        .and_then(|v| v.as_array())
        .and_then(|a| a.first())
        .and_then(|v| v.get("uhs"))
        .and_then(|v| v.as_str())
        .ok_or("Missing Xbox UHS")?;

    let xsts_body = json!({
        "Properties": {
            "SandboxId": "RETAIL",
            "UserTokens": [xbl_token]
        },
        "RelyingParty": "rp://api.minecraftservices.com/",
        "TokenType": "JWT"
    });
    let (ts, xsts) = http::post_json("https://xsts.auth.xboxlive.com/xsts/authorize", &xsts_body)?;
    if ts != 200 {
        return Err(format!("XSTS auth failed (HTTP {})", ts));
    }
    let xsts_token = xsts.get("Token").and_then(|v| v.as_str()).ok_or("Missing XSTS token")?;

    let mc_body = json!({
        "identityToken": format!("XBL3.0 x={};{}", uhs, xsts_token)
    });
    let (ms, mc) = http::post_json("https://api.minecraftservices.com/authentication/login_with_xbox", &mc_body)?;
    if ms != 200 {
        return Err(format!("Minecraft auth failed (HTTP {})", ms));
    }
    let mc_token = mc.get("access_token").and_then(|v| v.as_str()).ok_or("Missing Minecraft token")?.to_string();

    let (ps, prof) = http::get_json("https://api.minecraftservices.com/minecraft/profile", Some(&mc_token))?;
    if ps != 200 {
        return Err("This Microsoft account does not own Minecraft Java Edition.".to_string());
    }
    let username = prof.get("name").and_then(|v| v.as_str()).ok_or("Missing username")?.to_string();
    let uuid = prof.get("id").and_then(|v| v.as_str()).ok_or("Missing UUID")?.to_string();

    Ok(Account {
        username,
        uuid,
        access_token: mc_token,
        refresh_token,
    })
}

pub fn spawn_device_code_login(tx: Sender<AppEvent>) {
    thread::spawn(move || {
        let client_id = ms_client_id();
        let form = format!(
            "client_id={}&scope=XboxLive.signin%20offline_access",
            client_id
        );
        let (st, val) = match http::post_form("https://login.microsoftonline.com/consumers/oauth2/v2.0/devicecode", &form) {
            Ok(v) => v,
            Err(e) => {
                let _ = tx.send(AppEvent::MsAuthError(e));
                return;
            }
        };
        if st != 200 {
            let msg = val.get("error_description").and_then(|v| v.as_str()).unwrap_or("Device code request failed.");
            let _ = tx.send(AppEvent::MsAuthError(msg.to_string()));
            return;
        }
        let user_code = val.get("user_code").and_then(|v| v.as_str()).unwrap_or("").to_string();
        let device_code = val.get("device_code").and_then(|v| v.as_str()).unwrap_or("").to_string();
        let uri = val.get("verification_uri").and_then(|v| v.as_str()).unwrap_or("https://www.microsoft.com/link").to_string();
        let interval = val.get("interval").and_then(|v| v.as_u64()).unwrap_or(5).clamp(3, 15);
        let expires_in = val.get("expires_in").and_then(|v| v.as_u64()).unwrap_or(900);

        let _ = tx.send(AppEvent::MsDeviceCode {
            user_code,
            verification_uri: uri,
            expires_in: expires_in as u32,
        });

        let poll_form = format!(
            "grant_type=urn:ietf:params:oauth:grant-type:device_code&client_id={}&device_code={}",
            client_id, device_code
        );
        let deadline = std::time::Instant::now() + Duration::from_secs(expires_in);
        while std::time::Instant::now() < deadline {
            thread::sleep(Duration::from_secs(interval));
            let Ok((pst, pval)) = http::post_form("https://login.microsoftonline.com/consumers/oauth2/v2.0/token", &poll_form) else {
                continue;
            };
            if pst == 200 {
                let ms_tok = pval.get("access_token").and_then(|v| v.as_str()).unwrap_or("");
                let ref_tok = pval.get("refresh_token").and_then(|v| v.as_str()).unwrap_or("").to_string();
                match exchange_ms_token_for_mc(ms_tok, ref_tok) {
                    Ok(acc) => {
                        let _ = tx.send(AppEvent::MsSignedIn(acc));
                    }
                    Err(e) => {
                        let _ = tx.send(AppEvent::MsAuthError(e));
                    }
                }
                return;
            }
            let err = pval.get("error").and_then(|v| v.as_str()).unwrap_or("");
            if err == "authorization_pending" || err == "slow_down" {
                continue;
            }
            let _ = tx.send(AppEvent::MsAuthError(err.to_string()));
            return;
        }
        let _ = tx.send(AppEvent::MsAuthError("Sign-in code expired.".to_string()));
    });
}