pub const APP_NAME: &str = "com";
pub const APP_DISPLAY_NAME: &str = "com";
pub const APP_FULL_NAME: &str = "com client";
pub const APP_VERSION: &str = "2026-12-25";
pub const PUBLISHER: &str = "elistrrdev";
pub const REPO_URL: &str = "https://github.com/elistrrdev/com";
pub const RELEASES_URL: &str = "https://github.com/elistrrdev/com/releases";
pub const RELEASES_API_URL: &str = "https://api.github.com/repos/elistrrdev/com/releases";
pub const LICENSE_RAW_URL: &str = "https://raw.githubusercontent.com/elistrrdev/com/main/LICENSE";
pub const INSTALL_DIR_NAME: &str = "com-client";
pub const EXE_NAME: &str = "com.exe";
pub const UNINSTALL_EXE_NAME: &str = "uninstall.exe";
pub const INSTALLER_NAME: &str = "com-Installer.exe";
pub const APP_REG_KEY: &str = "SOFTWARE\\com-client";
pub const UNINSTALL_REG_KEY: &str = "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\com-client";
pub const SINGLE_INSTANCE_MUTEX: &str = "Local\\comClientSingleInstance";
pub const FOOTER_DISCLAIMER: &str = "Not affiliated with Mojang Studios or Microsoft.";

pub fn parse_release_version(tag: &str) -> Option<(u32, u32, u32, u32)> {
    let trimmed = tag.trim().trim_start_matches(['v', 'V']);
    let mut parts = trimmed.split('-');
    let year: u32 = parts.next()?.parse().ok()?;
    let month: u32 = parts.next()?.parse().ok()?;
    let day: u32 = parts.next()?.parse().ok()?;
    let hour: u32 = match parts.next() {
        Some(h) => h.parse().ok()?,
        None => 0,
    };
    if parts.next().is_some() {
        return None;
    }
    if !(1..=12).contains(&month) || !(1..=31).contains(&day) || hour > 23 {
        return None;
    }
    Some((year, month, day, hour))
}

pub fn is_newer_tag(current: &str, candidate: &str) -> bool {
    match (parse_release_version(current), parse_release_version(candidate)) {
        (Some(cur), Some(cand)) => cand > cur,
        _ => false,
    }
}