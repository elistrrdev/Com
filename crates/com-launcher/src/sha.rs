use windows::Win32::Security::Cryptography::{
    BCryptCloseAlgorithmProvider, BCryptHash, BCryptOpenAlgorithmProvider,
    BCRYPT_ALG_HANDLE, BCRYPT_OPEN_ALGORITHM_PROVIDER_FLAGS, BCRYPT_SHA1_ALGORITHM,
};

fn to_hex(bytes: &[u8]) -> String {
    let mut s = String::with_capacity(bytes.len() * 2);
    for b in bytes {
        s.push_str(&format!("{:02x}", b));
    }
    s
}

pub fn sha1_hex(data: &[u8]) -> String {
    let mut alg = BCRYPT_ALG_HANDLE::default();
    let mut digest = [0u8; 20];
    unsafe {
        if BCryptOpenAlgorithmProvider(&mut alg, BCRYPT_SHA1_ALGORITHM, None, BCRYPT_OPEN_ALGORITHM_PROVIDER_FLAGS(0)).is_ok() {
            let _ = BCryptHash(alg, None, data, &mut digest);
            let _ = BCryptCloseAlgorithmProvider(alg, 0);
        }
    }
    to_hex(&digest)
}