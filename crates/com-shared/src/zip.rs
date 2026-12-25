use std::fs;
use std::io;
use std::path::{Path, PathBuf};

use miniz_oxide::inflate::decompress_to_vec;

fn read_u16(b: &[u8], off: usize) -> Option<u16> {
    let s = b.get(off..off + 2)?;
    Some(u16::from_le_bytes([s[0], s[1]]))
}

fn read_u32(b: &[u8], off: usize) -> Option<u32> {
    let s = b.get(off..off + 4)?;
    Some(u32::from_le_bytes([s[0], s[1], s[2], s[3]]))
}

fn safe_rel_path(name: &str) -> Option<PathBuf> {
    let clean = name.replace('\\', "/");
    if clean.starts_with('/') || clean.contains(':') {
        return None;
    }
    let mut out = PathBuf::new();
    for part in clean.split('/') {
        if part.is_empty() || part == "." {
            continue;
        }
        if part == ".." {
            return None;
        }
        out.push(part);
    }
    if out.as_os_str().is_empty() { None } else { Some(out) }
}

pub fn extract_zip(data: &[u8], dest: &Path, filter: impl Fn(&str) -> Option<PathBuf>) -> io::Result<usize> {
    let mut eocd = None;
    let search_start = data.len().saturating_sub(65557);
    let mut i = data.len().saturating_sub(22);
    loop {
        if data.get(i..i + 4) == Some(&[0x50, 0x4b, 0x05, 0x06]) {
            eocd = Some(i);
            break;
        }
        if i <= search_start {
            break;
        }
        i -= 1;
    }
    let eocd = eocd.ok_or_else(|| io::Error::new(io::ErrorKind::InvalidData, "missing zip eocd"))?;
    let total = read_u16(data, eocd + 10).unwrap_or(0) as usize;
    let cd_offset = read_u32(data, eocd + 16).unwrap_or(0) as usize;

    fs::create_dir_all(dest)?;
    let mut pos = cd_offset;
    let mut extracted = 0usize;

    for _ in 0..total {
        if data.get(pos..pos + 4) != Some(&[0x50, 0x4b, 0x01, 0x02]) {
            break;
        }
        let method = read_u16(data, pos + 10).unwrap_or(0);
        let comp_size = read_u32(data, pos + 20).unwrap_or(0) as usize;
        let name_len = read_u16(data, pos + 28).unwrap_or(0) as usize;
        let extra_len = read_u16(data, pos + 30).unwrap_or(0) as usize;
        let comment_len = read_u16(data, pos + 32).unwrap_or(0) as usize;
        let local_off = read_u32(data, pos + 42).unwrap_or(0) as usize;
        let name = std::str::from_utf8(data.get(pos + 46..pos + 46 + name_len).unwrap_or(&[])).unwrap_or("");
        pos += 46 + name_len + extra_len + comment_len;

        if name.ends_with('/') {
            continue;
        }
        let Some(rel) = filter(name) else {
            continue;
        };
        let Some(safe) = safe_rel_path(&rel.to_string_lossy()) else {
            continue;
        };
        if data.get(local_off..local_off + 4) != Some(&[0x50, 0x4b, 0x03, 0x04]) {
            continue;
        }
        let l_name_len = read_u16(data, local_off + 26).unwrap_or(0) as usize;
        let l_extra_len = read_u16(data, local_off + 28).unwrap_or(0) as usize;
        let data_start = local_off + 30 + l_name_len + l_extra_len;
        let Some(slice) = data.get(data_start..data_start + comp_size) else {
            continue;
        };

        let bytes = match method {
            0 => slice.to_vec(),
            8 => decompress_to_vec(slice)
                .map_err(|_| io::Error::new(io::ErrorKind::InvalidData, "deflate failed"))?,
            _ => continue,
        };
        let out_path = dest.join(safe);
        if let Some(parent) = out_path.parent() {
            fs::create_dir_all(parent)?;
        }
        fs::write(out_path, bytes)?;
        extracted += 1;
    }
    Ok(extracted)
}

pub fn extract_all(data: &[u8], dest: &Path) -> io::Result<usize> {
    extract_zip(data, dest, |name| Some(PathBuf::from(name)))
}

pub fn extract_all_strip_top(data: &[u8], dest: &Path) -> io::Result<usize> {
    extract_zip(data, dest, |name| {
        let norm = name.replace('\\', "/");
        let idx = norm.find('/')?;
        let rest = &norm[idx + 1..];
        if rest.is_empty() { None } else { Some(PathBuf::from(rest)) }
    })
}