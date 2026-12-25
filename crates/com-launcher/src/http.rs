use std::ffi::c_void;

use windows::core::PCWSTR;
use windows::Win32::Networking::WinHttp::{
    WinHttpCloseHandle, WinHttpConnect, WinHttpOpen, WinHttpOpenRequest,
    WinHttpQueryDataAvailable, WinHttpQueryHeaders, WinHttpReadData, WinHttpReceiveResponse,
    WinHttpSendRequest, WinHttpSetTimeouts, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
    WINHTTP_FLAG_REFRESH, WINHTTP_FLAG_SECURE, WINHTTP_QUERY_FLAG_NUMBER,
    WINHTTP_QUERY_STATUS_CODE,
};

use crate::win::wide;

pub struct ParsedUrl {
    pub host: String,
    pub port: u16,
    pub path: String,
    pub secure: bool,
}

pub fn parse_url(url: &str) -> Option<ParsedUrl> {
    let (secure, rest) = if let Some(r) = url.strip_prefix("https://") {
        (true, r)
    } else if let Some(r) = url.strip_prefix("http://") {
        (false, r)
    } else {
        return None;
    };
    let (authority, path) = match rest.find('/') {
        Some(i) => (&rest[..i], &rest[i..]),
        None => (rest, "/"),
    };
    let (host, port) = match authority.rfind(':') {
        Some(i) => (authority[..i].to_string(), authority[i + 1..].parse().ok()?),
        None => (authority.to_string(), if secure { 443 } else { 80 }),
    };
    Some(ParsedUrl {
        host,
        port,
        path: path.to_string(),
        secure,
    })
}

pub fn request(
    method: &str,
    url: &str,
    content_type: Option<&str>,
    body: Option<&[u8]>,
    bearer: Option<&str>,
) -> Result<(u32, Vec<u8>), String> {
    let parsed = parse_url(url).ok_or_else(|| format!("Invalid URL: {}", url))?;
    let ua = wide("Com-Client");
    let host_w = wide(&parsed.host);
    let path_w = wide(&parsed.path);
    let verb_w = wide(method);

    let mut headers = String::from("Accept: application/json, */*\r\n");
    if let Some(ct) = content_type {
        headers.push_str(&format!("Content-Type: {}\r\n", ct));
    }
    if let Some(tok) = bearer {
        headers.push_str(&format!("Authorization: Bearer {}\r\n", tok));
    }
    let headers_w = wide(&headers);
    let body_slice = body.unwrap_or(&[]);

    unsafe {
        let session = WinHttpOpen(PCWSTR(ua.as_ptr()), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, None, None, 0);
        if session.is_null() {
            return Err("WinHttpOpen failed".to_string());
        }
        let _ = WinHttpSetTimeouts(session, 10000, 10000, 20000, 60000);

        let connect = WinHttpConnect(session, PCWSTR(host_w.as_ptr()), parsed.port, 0);
        if connect.is_null() {
            let _ = WinHttpCloseHandle(session);
            return Err(format!("Could not connect to {}", parsed.host));
        }

        let flags = if parsed.secure { WINHTTP_FLAG_SECURE | WINHTTP_FLAG_REFRESH } else { WINHTTP_FLAG_REFRESH };
        let req = WinHttpOpenRequest(connect, PCWSTR(verb_w.as_ptr()), PCWSTR(path_w.as_ptr()), None, None, std::ptr::null(), flags);
        if req.is_null() {
            let _ = WinHttpCloseHandle(connect);
            let _ = WinHttpCloseHandle(session);
            return Err("WinHttpOpenRequest failed".to_string());
        }

        let opt_ptr = if body_slice.is_empty() { None } else { Some(body_slice.as_ptr() as *const c_void) };
        let h_slice = &headers_w[..headers_w.len() - 1];
        let sent = WinHttpSendRequest(
            req,
            Some(h_slice),
            opt_ptr,
            body_slice.len() as u32,
            body_slice.len() as u32,
            0,
        );
        if sent.is_err() || WinHttpReceiveResponse(req, std::ptr::null_mut()).is_err() {
            let _ = WinHttpCloseHandle(req);
            let _ = WinHttpCloseHandle(connect);
            let _ = WinHttpCloseHandle(session);
            return Err(format!("Request failed for {}", parsed.host));
        }

        let mut status: u32 = 0;
        let mut status_len = std::mem::size_of::<u32>() as u32;
        let _ = WinHttpQueryHeaders(
            req,
            WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            None,
            Some(&mut status as *mut _ as *mut _),
            &mut status_len,
            std::ptr::null_mut(),
        );

        let mut out = Vec::new();
        loop {
            let mut avail: u32 = 0;
            if WinHttpQueryDataAvailable(req, &mut avail).is_err() || avail == 0 {
                break;
            }
            let mut chunk = vec![0u8; avail as usize];
            let mut read: u32 = 0;
            if WinHttpReadData(req, chunk.as_mut_ptr() as *mut _, avail, &mut read).is_err() || read == 0 {
                break;
            }
            out.extend_from_slice(&chunk[..read as usize]);
        }

        let _ = WinHttpCloseHandle(req);
        let _ = WinHttpCloseHandle(connect);
        let _ = WinHttpCloseHandle(session);
        Ok((status, out))
    }
}

pub fn get_bytes(url: &str) -> Result<Vec<u8>, String> {
    let (status, bytes) = request("GET", url, None, None, None)?;
    if status != 200 {
        return Err(format!("HTTP {} for {}", status, url));
    }
    Ok(bytes)
}

pub fn get_json(url: &str, bearer: Option<&str>) -> Result<(u32, serde_json::Value), String> {
    let (status, bytes) = request("GET", url, None, None, bearer)?;
    let val = serde_json::from_slice(&bytes).map_err(|e| format!("Invalid JSON: {}", e))?;
    Ok((status, val))
}

pub fn post_json(url: &str, payload: &serde_json::Value) -> Result<(u32, serde_json::Value), String> {
    let body = serde_json::to_vec(payload).map_err(|e| e.to_string())?;
    let (status, bytes) = request("POST", url, Some("application/json"), Some(&body), None)?;
    let val = serde_json::from_slice(&bytes).unwrap_or(serde_json::Value::Null);
    Ok((status, val))
}

pub fn post_form(url: &str, form_body: &str) -> Result<(u32, serde_json::Value), String> {
    let (status, bytes) = request("POST", url, Some("application/x-www-form-urlencoded"), Some(form_body.as_bytes()), None)?;
    let val = serde_json::from_slice(&bytes).unwrap_or(serde_json::Value::Null);
    Ok((status, val))
}