#pragma once

#include "shared/text.h"

struct ReleaseAsset {
    std::string tag;
    std::string url;
    std::string digest;

    bool verifies(const Bytes& data) const;
};

std::optional<ReleaseAsset> find_latest_release_asset(const std::string& api_url, std::string_view asset_name, std::string_view newer_than = {});