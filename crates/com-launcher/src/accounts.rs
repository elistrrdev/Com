use std::fs;
use std::sync::mpsc::Sender;
use std::thread;
use std::time::Duration;

use com_shared::{image_scale, paths, version};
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

fn url_encode(s: &str) -> String {
    let mut out = String::with_capacity(s.len() * 2);
    for b in s.bytes() {
        if b.is_ascii_alphanumeric() || matches!(b, b'-' | b'_' | b'.' | b'~') {
            out.push(b as char);
        } else {
            out.push_str(&format!("%{:02X}", b));
        }
    }
    out
}

fn custom_azure_client_id() -> Option<String> {
    let p = paths::config_dir().join("auth.json");
    let txt = fs::read_to_string(p).ok()?;
    let v = serde_json::from_str::<serde_json::Value>(&txt).ok()?;
    let id = v.get("client_id")?.as_str()?.trim();
    if id.is_empty() || id.eq_ignore_ascii_case(version::DEFAULT_MS_CLIENT_ID) {
        None
    } else {
        Some(id.to_string())
    }
}

fn base64_decode(input: &str) -> Option<Vec<u8>> {
    fn val(b: u8) -> Option<u8> {
        match b {
            b'A'..=b'Z' => Some(b - b'A'),
            b'a'..=b'z' => Some(b - b'a' + 26),
            b'0'..=b'9' => Some(b - b'0' + 52),
            b'+' => Some(62),
            b'/' => Some(63),
            _ => None,
        }
    }
    let clean: Vec<u8> = input.bytes().filter(|b| !b.is_ascii_whitespace()).collect();
    let mut out = Vec::with_capacity(clean.len() * 3 / 4);
    let mut i = 0;
    while i + 3 < clean.len() {
        let a = val(clean[i])?;
        let b = val(clean[i + 1])?;
        let c = if clean[i + 2] == b'=' { 0 } else { val(clean[i + 2])? };
        let d = if clean[i + 3] == b'=' { 0 } else { val(clean[i + 3])? };
        out.push((a << 2) | (b >> 4));
        if clean[i + 2] != b'=' {
            out.push((b << 4) | (c >> 2));
        }
        if clean[i + 3] != b'=' {
            out.push((c << 6) | d);
        }
        i += 4;
    }
    Some(out)
}

fn composite_head_bgra(skin_png: &[u8]) -> Option<Vec<u8>> {
    let img = image_scale::decode_png(skin_png)?;
    if img.width < 64 || img.height < 32 {
        return None;
    }
    let w = img.width as usize;
    let mut out = vec![0u8; 8 * 8 * 4];
    for y in 0..8usize {
        for x in 0..8usize {
            let base = ((8 + y) * w + (8 + x)) * 4;
            let mut r = img.rgba[base] as u32;
            let mut g = img.rgba[base + 1] as u32;
            let mut b = img.rgba[base + 2] as u32;
            let mut a = img.rgba[base + 3] as u32;
            let hat = ((8 + y) * w + (40 + x)) * 4;
            let ha = img.rgba[hat + 3] as u32;
            if ha > 0 {
                let inv = 255 - ha;
                r = (img.rgba[hat] as u32 * ha + r * inv + 127) / 255;
                g = (img.rgba[hat + 1] as u32 * ha + g * inv + 127) / 255;
                b = (img.rgba[hat + 2] as u32 * ha + b * inv + 127) / 255;
                a = 255;
            }
            let di = (y * 8 + x) * 4;
            out[di] = ((b * a + 127) / 255) as u8;
            out[di + 1] = ((g * a + 127) / 255) as u8;
            out[di + 2] = ((r * a + 127) / 255) as u8;
            out[di + 3] = a as u8;
        }
    }
    Some(out)
}

pub fn avatar_cache_path(uuid: &str) -> std::path::PathBuf {
    paths::avatars_dir().join(format!("{}.bgra", uuid.replace('-', "")))
}

pub fn load_cached_avatar(uuid: &str) -> Option<Vec<u8>> {
    let bytes = fs::read(avatar_cache_path(uuid)).ok()?;
    if bytes.len() == 8 * 8 * 4 { Some(bytes) } else { None }
}

pub fn spawn_avatar_fetch(uuid: String, tx: Sender<AppEvent>) {
    if let Some(cached) = load_cached_avatar(&uuid) {
        let _ = tx.send(AppEvent::AvatarReady { uuid, bgra: cached });
        return;
    }
    thread::spawn(move || {
        let clean = uuid.replace('-', "");
        let url = format!("https://sessionserver.mojang.com/session/minecraft/profile/{}", clean);
        let Ok((st, prof)) = http::get_json(&url, None) else { return };
        if st != 200 {
            return;
        }
        let b64 = prof
            .get("properties")
            .and_then(|p| p.as_array())
            .and_then(|arr| arr.iter().find(|e| e.get("name").and_then(|n| n.as_str()) == Some("textures")))
            .and_then(|e| e.get("value"))
            .and_then(|v| v.as_str());
        let Some(b64) = b64 else { return };
        let Some(decoded) = base64_decode(b64) else { return };
        let Ok(tex_json) = serde_json::from_slice::<serde_json::Value>(&decoded) else { return };
        let Some(skin_url) = tex_json.get("textures").and_then(|t| t.get("SKIN")).and_then(|s| s.get("url")).and_then(|v| v.as_str()) else {
            return;
        };
        let skin_url = skin_url.replace("http://", "https://");
        let Ok(skin_bytes) = http::get_bytes(&skin_url) else { return };
        let Some(head_bgra) = composite_head_bgra(&skin_bytes) else { return };
        let dir = paths::avatars_dir();
        let _ = fs::create_dir_all(&dir);
        let _ = fs::write(avatar_cache_path(&uuid), &head_bgra);
        let _ = tx.send(AppEvent::AvatarReady { uuid, bgra: head_bgra });
    });
}

fn exchange_ms_token_for_mc(ms_access_token: &str, refresh_token: String, use_d_prefix: bool) -> Result<Account, String> {
    let rps_ticket = if use_d_prefix {
        format!("d={}", ms_access_token)
    } else {
        ms_access_token.to_string()
    };
    let xbl_body = json!({
        "Properties": {
            "AuthMethod": "RPS",
            "SiteName": "user.auth.xboxlive.com",
            "RpsTicket": rps_ticket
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

pub fn refresh_account(account: &Account) -> Result<Account, String> {
    if account.refresh_token.trim().is_empty() {
        return Err("Session expired. Please sign in again.".to_string());
    }
    let azure = custom_azure_client_id();
    let (use_d_prefix, client_id, tok_url, scope) = if let Some(cid) = azure {
        (
            true,
            cid,
            "https://login.microsoftonline.com/consumers/oauth2/v2.0/token",
            "XboxLive.signin offline_access",
        )
    } else {
        (
            false,
            version::DEFAULT_MS_CLIENT_ID.to_string(),
            "https://login.live.com/oauth20_token.srf",
            "service::user.auth.xboxlive.com::MBI_SSL",
        )
    };
    let form = format!(
        "client_id={}&scope={}&grant_type=refresh_token&refresh_token={}",
        url_encode(&client_id),
        url_encode(scope),
        url_encode(&account.refresh_token)
    );
    let (st, val) = http::post_form(tok_url, &form)?;
    if st != 200 {
        return Err("Session expired. Please sign in again.".to_string());
    }
    let ms_tok = val.get("access_token").and_then(|v| v.as_str()).ok_or("Missing refreshed Microsoft token")?;
    let next_refresh = val
        .get("refresh_token")
        .and_then(|v| v.as_str())
        .filter(|s| !s.is_empty())
        .unwrap_or(&account.refresh_token)
        .to_string();
    exchange_ms_token_for_mc(ms_tok, next_refresh, use_d_prefix)
}

pub fn spawn_device_code_login(tx: Sender<AppEvent>) {
    thread::spawn(move || {
        let azure = custom_azure_client_id();
        let (use_d_prefix, client_id, dc_url, dc_form, tok_url) = if let Some(cid) = azure {
            let form = format!("client_id={}&scope=XboxLive.signin%20offline_access", url_encode(&cid));
            (
                true,
                cid,
                "https://login.microsoftonline.com/consumers/oauth2/v2.0/devicecode",
                form,
                "https://login.microsoftonline.com/consumers/oauth2/v2.0/token",
            )
        } else {
            let cid = version::DEFAULT_MS_CLIENT_ID.to_string();
            let form = format!(
                "client_id={}&scope=service%3A%3Auser.auth.xboxlive.com%3A%3AMBI_SSL&response_type=device_code",
                url_encode(&cid)
            );
            (
                false,
                cid,
                "https://login.live.com/oauth20_connect.srf",
                form,
                "https://login.live.com/oauth20_token.srf",
            )
        };

        let (st, val) = match http::post_form(dc_url, &dc_form) {
            Ok(v) => v,
            Err(e) => {
                let _ = tx.send(AppEvent::MsAuthError(e));
                return;
            }
        };
        if st != 200 {
            let desc = val.get("error_description").and_then(|v| v.as_str()).unwrap_or("");
            let msg = if !desc.is_empty() {
                desc.lines().next().unwrap_or(desc).to_string()
            } else {
                format!("Device code request failed (HTTP {}).", st)
            };
            let _ = tx.send(AppEvent::MsAuthError(msg));
            return;
        }
        let user_code = val.get("user_code").and_then(|v| v.as_str()).unwrap_or("").to_string();
        let device_code = val.get("device_code").and_then(|v| v.as_str()).unwrap_or("").to_string();
        let uri = val.get("verification_uri").and_then(|v| v.as_str()).unwrap_or("https://www.microsoft.com/link").to_string();
        let interval = val.get("interval").and_then(|v| v.as_u64()).unwrap_or(5).clamp(3, 15);
        let expires_in = val.get("expires_in").and_then(|v| v.as_u64()).unwrap_or(900);

        if user_code.is_empty() || device_code.is_empty() {
            let _ = tx.send(AppEvent::MsAuthError("Microsoft returned an empty device code.".to_string()));
            return;
        }

        let _ = tx.send(AppEvent::MsDeviceCode {
            user_code,
            verification_uri: uri,
            expires_in: expires_in as u32,
        });

        let poll_form = format!(
            "grant_type=urn:ietf:params:oauth:grant-type:device_code&client_id={}&device_code={}",
            url_encode(&client_id),
            url_encode(&device_code)
        );
        let deadline = std::time::Instant::now() + Duration::from_secs(expires_in);
        while std::time::Instant::now() < deadline {
            thread::sleep(Duration::from_secs(interval));
            let Ok((pst, pval)) = http::post_form(tok_url, &poll_form) else {
                continue;
            };
            if pst == 200 {
                let ms_tok = pval.get("access_token").and_then(|v| v.as_str()).unwrap_or("");
                let ref_tok = pval.get("refresh_token").and_then(|v| v.as_str()).unwrap_or("").to_string();
                match exchange_ms_token_for_mc(ms_tok, ref_tok, use_d_prefix) {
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
            let _ = tx.send(AppEvent::MsAuthError(if err.is_empty() { format!("Sign-in failed (HTTP {}).", pst) } else { err.to_string() }));
            return;
        }
        let _ = tx.send(AppEvent::MsAuthError("Sign-in code expired.".to_string()));
    });
}