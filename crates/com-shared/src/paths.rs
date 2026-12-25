use std::env;
use std::fs;
use std::io;
use std::path::PathBuf;

pub fn data_root() -> PathBuf {
    if let Some(appdata) = env::var_os("APPDATA") {
        PathBuf::from(appdata).join("Com-Client")
    } else if let Some(profile) = env::var_os("USERPROFILE") {
        PathBuf::from(profile).join("AppData").join("Roaming").join("Com-Client")
    } else {
        PathBuf::from("Com-Client")
    }
}

pub fn config_dir() -> PathBuf {
    data_root().join("config")
}

pub fn game_dir() -> PathBuf {
    data_root().join("game")
}

pub fn versions_dir() -> PathBuf {
    data_root().join("versions")
}

pub fn assets_dir() -> PathBuf {
    data_root().join("assets")
}

pub fn libraries_dir() -> PathBuf {
    data_root().join("libraries")
}

pub fn jre_dir() -> PathBuf {
    data_root().join("jre")
}

pub fn java8_dir() -> PathBuf {
    jre_dir().join("java8")
}

pub fn downloads_dir() -> PathBuf {
    data_root().join("downloads")
}

pub fn logs_dir() -> PathBuf {
    data_root().join("logs")
}

pub fn crash_reports_dir() -> PathBuf {
    data_root().join("crash-reports")
}

pub fn mods_dir() -> PathBuf {
    data_root().join("mods")
}

pub fn avatars_dir() -> PathBuf {
    data_root().join("avatars")
}

pub fn temp_dir() -> PathBuf {
    env::temp_dir().join("Com-temp")
}

pub fn ensure_data_layout() -> io::Result<()> {
    for dir in [
        data_root(),
        config_dir(),
        game_dir(),
        versions_dir(),
        versions_dir().join("1.7.10"),
        versions_dir().join("1.8.9"),
        assets_dir(),
        assets_dir().join("indexes"),
        assets_dir().join("objects"),
        libraries_dir(),
        jre_dir(),
        java8_dir(),
        downloads_dir(),
        logs_dir(),
        crash_reports_dir(),
        mods_dir(),
        mods_dir().join("1.7.10"),
        mods_dir().join("1.8.9"),
        avatars_dir(),
    ] {
        fs::create_dir_all(dir)?;
    }
    Ok(())
}