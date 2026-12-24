use miniz_oxide::deflate::compress_to_vec;
use miniz_oxide::inflate::decompress_to_vec_with_limit;

pub const PAYLOAD_MAGIC: &[u8; 4] = b"CMD1";
pub const MAX_PAYLOAD_SIZE: usize = 128 * 1024 * 1024;

pub fn pack(data: &[u8]) -> Vec<u8> {
    let compressed = compress_to_vec(data, 9);
    let mut out = Vec::with_capacity(8 + compressed.len());
    out.extend_from_slice(PAYLOAD_MAGIC);
    out.extend_from_slice(&(data.len() as u32).to_le_bytes());
    out.extend_from_slice(&compressed);
    out
}

pub fn unpacked_size(data: &[u8]) -> usize {
    if data.len() >= 8 && &data[..4] == PAYLOAD_MAGIC {
        let raw = u32::from_le_bytes([data[4], data[5], data[6], data[7]]) as usize;
        if raw > 0 && raw <= MAX_PAYLOAD_SIZE {
            return raw;
        }
    }
    data.len()
}

pub fn unpack(data: &[u8]) -> Option<Vec<u8>> {
    if data.is_empty() {
        return None;
    }
    if data.len() >= 8 && &data[..4] == PAYLOAD_MAGIC {
        let raw = u32::from_le_bytes([data[4], data[5], data[6], data[7]]) as usize;
        if raw == 0 || raw > MAX_PAYLOAD_SIZE {
            return None;
        }
        let decompressed = decompress_to_vec_with_limit(&data[8..], raw).ok()?;
        if decompressed.len() != raw {
            return None;
        }
        return Some(decompressed);
    }
    Some(data.to_vec())
}