use std::env;
use std::fs;
use std::path::PathBuf;

fn main() {
    let manifest_dir = PathBuf::from(env::var("CARGO_MANIFEST_DIR").unwrap());
    let out_dir = PathBuf::from(env::var("OUT_DIR").unwrap());
    let profile = env::var("PROFILE").unwrap_or_else(|_| "release".to_string());
    let workspace_root = manifest_dir.join("..").join("..");
    let exe_path = workspace_root.join("target").join(&profile).join("Com.exe");
    let packed_path = out_dir.join("Com.exe.cmd1");

    println!("cargo:rerun-if-changed=installer.manifest");
    println!("cargo:rerun-if-changed=../../assets/logo.ico");
    println!("cargo:rerun-if-changed=../../assets/logo-bg.ico");
    println!("cargo:rerun-if-changed={}", exe_path.display());

    let raw = fs::read(&exe_path).unwrap_or_else(|e| {
        panic!("missing built Com.exe at {}: {} (build com-launcher first)", exe_path.display(), e)
    });
    let compressed = miniz_oxide::deflate::compress_to_vec(&raw, 9);
    let mut payload = Vec::with_capacity(8 + compressed.len());
    payload.extend_from_slice(b"CMD1");
    payload.extend_from_slice(&(raw.len() as u32).to_le_bytes());
    payload.extend_from_slice(&compressed);
    fs::write(&packed_path, payload).expect("write payload");

    let ico_bg = workspace_root.join("assets").join("logo-bg.ico").display().to_string().replace('\\', "/");
    let ico_logo = workspace_root.join("assets").join("logo.ico").display().to_string().replace('\\', "/");
    let manifest = manifest_dir.join("installer.manifest").display().to_string().replace('\\', "/");
    let payload_str = packed_path.display().to_string().replace('\\', "/");

    let rc = format!(
        "1 ICON \"{}\"\n\
         2 ICON \"{}\"\n\
         101 RCDATA \"{}\"\n\
         1 24 \"{}\"\n\
         1 VERSIONINFO\n\
         FILEVERSION 2026,12,25,0\n\
         PRODUCTVERSION 2026,12,25,0\n\
         FILEFLAGSMASK 0x3fL\n\
         FILEFLAGS 0x0L\n\
         FILEOS 0x40004L\n\
         FILETYPE 0x1L\n\
         FILESUBTYPE 0x0L\n\
         BEGIN\n\
             BLOCK \"StringFileInfo\"\n\
             BEGIN\n\
                 BLOCK \"040904b0\"\n\
                 BEGIN\n\
                     VALUE \"CompanyName\", \"elistrrdev\"\n\
                     VALUE \"FileDescription\", \"Com Setup\"\n\
                     VALUE \"FileVersion\", \"2026-12-26\"\n\
                     VALUE \"InternalName\", \"Com-Installer\"\n\
                     VALUE \"LegalCopyright\", \"Copyright (c) 2026 elistrrdev. All rights reserved.\"\n\
                     VALUE \"OriginalFilename\", \"Com-Installer.exe\"\n\
                     VALUE \"ProductName\", \"Com\"\n\
                     VALUE \"ProductVersion\", \"2026-12-26\"\n\
                 END\n\
             END\n\
             BLOCK \"VarFileInfo\"\n\
             BEGIN\n\
                 VALUE \"Translation\", 0x409, 1200\n\
             END\n\
         END",
        ico_bg, ico_logo, payload_str, manifest
    );
    let rc_path = out_dir.join("installer.rc");
    fs::write(&rc_path, rc).expect("write rc");
    embed_resource::compile(&rc_path, embed_resource::NONE).manifest_optional().unwrap();
}