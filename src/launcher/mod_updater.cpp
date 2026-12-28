#include "launcher/mod_updater.h"

#include "launcher/http.h"
#include "launcher/release_assets.h"
#include "launcher/updater.h"
#include "shared/files.h"
#include "shared/paths.h"
#include "shared/version.h"

namespace mod_updater {

namespace {

using Tags = std::map<std::string, std::string>;

struct ModState {
    Tags installed_tags;
    Tags optimizer_tags;

    Tags& tags(Component c) { return c == Component::Mod ? installed_tags : optimizer_tags; }
};

struct ComponentInfo {
    const char* name;
    const char* local_dir;
    const char* releases_url;
};

ComponentInfo info(Component c) {
    if (c == Component::Mod) {
        return {"Com-Mod", "mod", version::MOD_RELEASES_API_URL};
    }
    return {"Com-Optimizer", "optimizer", version::OPTIMIZER_RELEASES_API_URL};
}

std::string state_path() {
    return files::join(paths::config_dir(), "mod_state.json");
}

bool read_tags(const json::Value& v, Tags& out) {
    if (v.is_null()) {
        return true;
    }
    for (const auto& [key, tag] : v.fields()) {
        if (!tag.is_string()) {
            return false;
        }
        out[key] = tag.str();
    }
    return v.is_object();
}

ModState load_state() {
    auto raw = files::read_text(state_path());
    auto v = raw ? json::parse(*raw).value : std::nullopt;
    ModState state;
    if (!v || !read_tags((*v)["installed_tags"], state.installed_tags) || !read_tags((*v)["optimizer_tags"], state.optimizer_tags)) {
        return {};
    }
    return state;
}

json::Value tags_json(const Tags& tags) {
    json::Value v = json::Value::object();
    for (const auto& [key, tag] : tags) {
        v.set(key, tag);
    }
    return v;
}

void save_state(const ModState& state) {
    files::create_dirs(paths::config_dir());
    files::write(state_path(), json::dump_pretty(json::Value::object({
        {"installed_tags", tags_json(state.installed_tags)},
        {"optimizer_tags", tags_json(state.optimizer_tags)},
    })));
}

std::string jar_name(Component c, const std::string& version_id) {
    return std::string(info(c).name) + "-" + version_id + ".jar";
}

bool is_valid_jar(const Bytes& bytes) {
    return bytes.size() > 22 && memcmp(bytes.data(), "PK\x03\x04", 4) == 0;
}

std::optional<std::string> find_local_dev_jar(Component c, const std::string& version_id) {
    if (updater::is_installed_copy()) {
        return std::nullopt;
    }
    for (const std::string& dir : files::ancestor_dirs(files::self_exe(), 4)) {
        std::string candidate = files::join(files::join(files::join(dir, info(c).local_dir), "builds"), jar_name(c, version_id));
        auto bytes = files::is_file(candidate) ? files::read(candidate) : std::nullopt;
        if (bytes && is_valid_jar(*bytes)) {
            return candidate;
        }
    }
    return std::nullopt;
}

bool install_jar(const std::string& target, const Bytes& bytes) {
    if (auto parent = files::parent(target)) {
        files::create_dirs(*parent);
    }
    std::string tmp = target + ".tmp";
    if (files::write(tmp, bytes)) {
        return false;
    }
    if (files::rename(tmp, target)) {
        return true;
    }
    files::remove(tmp);
    return false;
}

}

std::optional<std::string> ensure_jar(Component c, const std::string& version_id, const StatusFn& status) {
    if (version_id != "1.8.9" && version_id != "1.7.10") {
        return std::nullopt;
    }
    std::string label = std::string(info(c).name) + " " + version_id;
    if (auto local = find_local_dev_jar(c, version_id)) {
        status("Using local " + label + " build...");
        return local;
    }
    std::string target = files::join(files::join(paths::core_dir(), version_id), jar_name(c, version_id));
    bool cached = files::is_file(target);
    ModState state = load_state();
    Tags& tags = state.tags(c);
    auto current = tags.find(version_id);

    status("Checking " + label + " updates...");
    auto latest = find_latest_release_asset(info(c).releases_url, jar_name(c, version_id));
    bool up_to_date = cached && latest && current != tags.end() && !version::is_newer_tag(current->second, latest->tag);
    if (latest && !up_to_date) {
        status("Updating " + label + " (" + latest->tag + ")...");
        auto bytes = http::get_bytes(latest->url);
        if (bytes && is_valid_jar(*bytes) && install_jar(target, *bytes)) {
            tags[version_id] = latest->tag;
            save_state(state);
            return target;
        }
    }
    return files::is_file(target) ? std::optional(target) : std::nullopt;
}

std::optional<std::string> read_installed_tag(Component c, const std::string& version_id) {
    if (find_local_dev_jar(c, version_id)) {
        return std::nullopt;
    }
    ModState state = load_state();
    Tags& tags = state.tags(c);
    auto it = tags.find(version_id);
    return it == tags.end() ? std::nullopt : std::optional(it->second);
}

}