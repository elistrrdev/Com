#include "launcher/jre.h"

#include "launcher/http.h"
#include "shared/files.h"
#include "shared/zip.h"

namespace {

constexpr char AZUL_JRE8_API[] = "https://api.azul.com/metadata/v1/zulu/packages/?java_version=8&os=windows&arch=x64&archive_type=zip&java_package_type=jre&latest=true&release_status=ga&javafx_bundled=false";
constexpr char ADOPTIUM_GH_API[] = "https://api.github.com/repos/adoptium/temurin8-binaries/releases/latest";

using R = Result<std::string>;

R resolve_azul_url() {
    auto res = http::get_json(AZUL_JRE8_API);
    if (!res) {
        return R::fail(res.error);
    }
    if (res->status != 200) {
        return R::fail("Azul API HTTP " + std::to_string(res->status));
    }
    if (!res->value.is_array()) {
        return R::fail("Azul API returned unexpected JSON");
    }
    for (const json::Value& item : res->value.items()) {
        std::string url = item["download_url"].str();
        if (url.ends_with("win_x64.zip")) {
            return url;
        }
    }
    return R::fail("No win_x64.zip found in Azul response");
}

R resolve_adoptium_github_url() {
    auto res = http::get_json(ADOPTIUM_GH_API);
    if (!res) {
        return R::fail(res.error);
    }
    if (res->status != 200) {
        return R::fail("Adoptium GitHub API HTTP " + std::to_string(res->status));
    }
    if (!res->value["assets"].is_array()) {
        return R::fail("Missing GitHub assets");
    }
    for (const json::Value& a : res->value["assets"].items()) {
        std::string name = a["name"].str();
        std::string url = a["browser_download_url"].str();
        if (name.starts_with("OpenJDK8U-jre_x64_windows_hotspot_") && name.ends_with(".zip") && !url.empty()) {
            return url;
        }
    }
    return R::fail("No Temurin JRE 8 x64 zip found on GitHub");
}

}

Result<std::string> ensure_jre8(const std::string& dest, const StatusFn& status) {
    std::string exe = files::join(dest, "bin\\java.exe");
    if (files::exists(exe)) {
        return exe;
    }
    status("Looking for Java 8", 0.0f);
    auto url = resolve_azul_url();
    if (!url) {
        url = resolve_adoptium_github_url();
    }
    if (!url) {
        return url;
    }
    status("Downloading Java 8", 0.05f);
    auto bytes = http::get_bytes(*url, [&](uint64_t done, uint64_t total) {
        status("Downloading Java 8", 0.05f + 0.8f * http::part(done, total));
    });
    if (!bytes) {
        return R::fail(bytes.error);
    }
    status("Unpacking Java 8", 0.85f);
    files::remove_tree(dest);
    auto extracted = zip::extract_strip_top(*bytes, dest);
    if (!extracted) {
        return R::fail("JRE extract failed: " + extracted.error);
    }
    if (!files::exists(exe)) {
        return R::fail("Downloaded JRE 8 archive did not contain bin\\java.exe");
    }
    return exe;
}