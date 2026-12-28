#include "launcher/release_assets.h"

#include "launcher/http.h"
#include "launcher/sha.h"
#include "shared/version.h"

bool ReleaseAsset::verifies(const Bytes& data) const {
    std::string actual = sha256_hex(data);
    return !actual.empty() && text::iequals(digest, "sha256:" + actual);
}

std::optional<ReleaseAsset> find_latest_release_asset(const std::string& api_url, std::string_view asset_name, std::string_view newer_than) {
    auto res = http::get_json(api_url);
    if (!res || res->status != 200) {
        return std::nullopt;
    }
    std::optional<ReleaseAsset> best;
    for (const json::Value& rel : res->value.items()) {
        std::string tag = rel["tag_name"].str();
        if (rel["draft"].boolean() || !version::parse_release_version(tag)) {
            continue;
        }
        if (!newer_than.empty() && !version::is_newer_tag(newer_than, tag)) {
            continue;
        }
        for (const json::Value& a : rel["assets"].items()) {
            std::string url = a["browser_download_url"].str();
            if (!text::iequals(a["name"].str(), asset_name) || url.empty()) {
                continue;
            }
            if (!best || version::is_newer_tag(best->tag, tag)) {
                best = ReleaseAsset{tag, url, a["digest"].str()};
            }
        }
    }
    return best;
}