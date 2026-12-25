pub const APP_NAME: &str = "Com";
pub const APP_DISPLAY_NAME: &str = "Com";
pub const APP_FULL_NAME: &str = "Com Client";
pub const APP_VERSION: &str = "2026-12-26";
pub const PUBLISHER: &str = "elistrrdev";
pub const REPO_URL: &str = "https://github.com/elistrrdev/Com";
pub const RELEASES_URL: &str = "https://github.com/elistrrdev/Com/releases";
pub const RELEASES_API_URL: &str = "https://api.github.com/repos/elistrrdev/Com/releases";
pub const MOD_REPO_URL: &str = "https://github.com/elistrrdev/Com-Mod";
pub const MOD_RELEASES_API_URL: &str = "https://api.github.com/repos/elistrrdev/Com-Mod/releases";
pub const LAUNCHWRAPPER_URL: &str = "https://libraries.minecraft.net/net/minecraft/launchwrapper/1.12/launchwrapper-1.12.jar";
pub const LAUNCHWRAPPER_REL_PATH: &str = "net\\minecraft\\launchwrapper\\1.12\\launchwrapper-1.12.jar";
pub const LAUNCHWRAPPER_SHA1: &str = "111e7bea9c968cdb3d06ef4632bf7ff0824d0f36";
pub const ASM_ALL_URL: &str = "https://libraries.minecraft.net/org/ow2/asm/asm-all/5.0.3/asm-all-5.0.3.jar";
pub const ASM_ALL_REL_PATH: &str = "org\\ow2\\asm\\asm-all\\5.0.3\\asm-all-5.0.3.jar";
pub const ASM_ALL_SHA1: &str = "4333508b8dd8ee72aa4e39afa713b3a74579b773";
pub const LICENSE_RAW_URL: &str = "https://raw.githubusercontent.com/elistrrdev/Com/main/LICENSE";
pub const INSTALL_DIR_NAME: &str = "Com-Client";
pub const EXE_NAME: &str = "Com.exe";
pub const UNINSTALL_EXE_NAME: &str = "uninstall.exe";
pub const INSTALLER_NAME: &str = "Com-Installer.exe";
pub const APP_REG_KEY: &str = "SOFTWARE\\Com-Client";
pub const UNINSTALL_REG_KEY: &str = "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Com-Client";
pub const SINGLE_INSTANCE_MUTEX: &str = "Local\\ComClientSingleInstance";
pub const FOOTER_DISCLAIMER: &str = "Not affiliated with Mojang Studios or Microsoft.";
pub const DEFAULT_MS_CLIENT_ID: &str = "00000000402b5328";
pub const DISCORD_CLIENT_ID: &str = "1585815939314876510";
pub const DISCORD_INVITE_URL: &str = "https://discord.gg/8wnFXB8RpC";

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