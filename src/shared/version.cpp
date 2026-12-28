#include "shared/version.h"

#include "shared/text.h"

namespace version {

std::optional<ReleaseVersion> parse_release_version(std::string_view tag) {
    std::string_view rest = text::trim(tag);
    while (!rest.empty() && (rest.front() == 'v' || rest.front() == 'V')) {
        rest.remove_prefix(1);
    }
    ReleaseVersion out{};
    size_t count = 0;
    while (true) {
        size_t dash = rest.find('-');
        auto part = text::parse_u32(rest.substr(0, dash));
        if (!part || count == out.size()) {
            return std::nullopt;
        }
        out[count++] = *part;
        if (dash == std::string_view::npos) {
            break;
        }
        rest.remove_prefix(dash + 1);
    }
    if (count < 3 || out[1] < 1 || out[1] > 12 || out[2] < 1 || out[2] > 31 || out[3] > 23) {
        return std::nullopt;
    }
    return out;
}

bool is_newer_tag(std::string_view current, std::string_view candidate) {
    auto cur = parse_release_version(current);
    auto cand = parse_release_version(candidate);
    return cur && cand && *cand > *cur;
}

}