#pragma once

namespace version {

inline constexpr char APP_NAME[] = "Com";
inline constexpr char APP_VERSION[] = "2026-12-31-03";
inline constexpr char PUBLISHER[] = "elistrrdev";
inline constexpr char REPO_URL[] = "https://github.com/elistrrdev/Com";
inline constexpr char RELEASES_API_URL[] = "https://api.github.com/repos/elistrrdev/Com/releases";
inline constexpr char MOD_RELEASES_API_URL[] = "https://api.github.com/repos/elistrrdev/Com-Mod/releases";
inline constexpr char OPTIMIZER_RELEASES_API_URL[] = "https://api.github.com/repos/elistrrdev/Com-Optimizer/releases";
inline constexpr char LAUNCHWRAPPER_URL[] = "https://libraries.minecraft.net/net/minecraft/launchwrapper/1.12/launchwrapper-1.12.jar";
inline constexpr char LAUNCHWRAPPER_REL_PATH[] = "net\\minecraft\\launchwrapper\\1.12\\launchwrapper-1.12.jar";
inline constexpr char LAUNCHWRAPPER_SHA1[] = "111e7bea9c968cdb3d06ef4632bf7ff0824d0f36";
inline constexpr char JNA_URL[] = "https://libraries.minecraft.net/net/java/dev/jna/jna/3.4.0/jna-3.4.0.jar";
inline constexpr char JNA_REL_PATH[] = "net\\java\\dev\\jna\\jna\\3.4.0\\jna-3.4.0.jar";
inline constexpr char JNA_SHA1[] = "803ff252fedbd395baffd43b37341dc4a150a554";
inline constexpr char LICENSE_RAW_URL[] = "https://raw.githubusercontent.com/elistrrdev/Com/main/LICENSE";
inline constexpr char INSTALL_DIR_NAME[] = "Com-Client";
inline constexpr char EXE_NAME[] = "Com.exe";
inline constexpr char UNINSTALL_EXE_NAME[] = "uninstall.exe";
inline constexpr char INSTALLER_NAME[] = "Com-Installer.exe";
inline constexpr char SHORTCUT_NAME[] = "Com Client.lnk";
inline constexpr char OLD_SHORTCUT_NAME[] = "Com.lnk";
inline constexpr char APP_REG_KEY[] = "SOFTWARE\\Com-Client";
inline constexpr char UNINSTALL_REG_KEY[] = "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Com-Client";
inline constexpr char URL_SCHEME[] = "com-client";
inline constexpr char URL_SCHEME_REG_KEY[] = "Software\\Classes\\com-client";
inline constexpr char RUN_REG_KEY[] = "Software\\Microsoft\\Windows\\CurrentVersion\\Run";
inline constexpr char RUN_VALUE_NAME[] = "Com-Client";
inline constexpr char SINGLE_INSTANCE_MUTEX[] = "Local\\ComClientSingleInstance";
inline constexpr char DISCLAIMER[] = "Not affiliated with Mojang Studios or Microsoft.";
inline constexpr char DEFAULT_MS_CLIENT_ID[] = "00000000402b5328";
inline constexpr char DISCORD_CLIENT_ID[] = "1585815939314876510";
inline constexpr char DISCORD_INVITE_URL[] = "https://discord.gg/8wnFXB8RpC";

using ReleaseVersion = std::array<uint32_t, 4>;

std::optional<ReleaseVersion> parse_release_version(std::string_view tag);
bool is_newer_tag(std::string_view current, std::string_view candidate);

}