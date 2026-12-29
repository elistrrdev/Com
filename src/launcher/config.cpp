#include "launcher/config.h"

#include "launcher/json.h"
#include "shared/files.h"
#include "shared/paths.h"

namespace {

template <class T>
bool read_value(const json::Value& v, T& out) {
    if constexpr (std::is_same_v<T, std::string>) {
        out = v.str();
        return v.is_string();
    } else if constexpr (std::is_same_v<T, bool>) {
        out = v.boolean();
        return v.as_bool().has_value();
    } else {
        auto n = v.as_u64();
        if (!n || *n > std::numeric_limits<T>::max()) {
            return false;
        }
        out = static_cast<T>(*n);
        return true;
    }
}

template <class S, class Visit>
void visit_settings(S& s, Visit visit) {
    visit("selected_version", s.selected_version);
    visit("show_advanced", s.show_advanced);
    visit("ram_mb", s.ram_mb);
    visit("preallocate", s.preallocate);
    visit("res_width", s.res_width);
    visit("res_height", s.res_height);
    visit("fullscreen", s.fullscreen);
    visit("intel_perf_flag", s.intel_perf_flag);
    visit("jvm_args", s.jvm_args);
    visit("on_game_error", s.on_game_error);
    visit("on_game_crash", s.on_game_crash);
    visit("pre_launch_cmd", s.pre_launch_cmd);
    visit("wrapper_cmd", s.wrapper_cmd);
    visit("post_exit_cmd", s.post_exit_cmd);
    visit("on_game_launch", s.on_game_launch);
    visit("on_game_close", s.on_game_close);
    visit("discord_rpc", s.discord_rpc);
    visit("on_system_startup", s.on_system_startup);
    visit("deep_link_behavior", s.deep_link_behavior);
    visit("deep_link_version", s.deep_link_version);
    visit("game_dir", s.game_dir);
    visit("downloads_dir", s.downloads_dir);
    visit("jre_dir", s.jre_dir);
}

json::Value to_json(const std::string& v) { return v; }
json::Value to_json(bool v) { return v; }
json::Value to_json(uint32_t v) { return v; }
json::Value to_json(uint8_t v) { return static_cast<uint32_t>(v); }

void save_config(const char* name, const json::Value& v) {
    std::string dir = paths::config_dir();
    files::create_dirs(dir);
    files::write_atomic(files::join(dir, name), json::dump_pretty(v));
}

std::optional<json::Value> load_config(const char* name) {
    auto text = files::read_text(files::join(paths::config_dir(), name));
    if (!text) {
        return std::nullopt;
    }
    return json::parse(*text).value;
}

}

Settings::Settings() : game_dir(paths::game_dir()), downloads_dir(paths::downloads_dir()), jre_dir(paths::jre_dir()) {}

Settings Settings::load() {
    auto v = load_config("settings.json");
    if (!v || !v->is_object()) {
        return {};
    }
    Settings s;
    bool ok = true;
    visit_settings(s, [&](const char* key, auto& field) {
        if (const json::Value* found = v->find(key)) {
            ok = read_value(*found, field) && ok;
        }
    });
    if (!ok) {
        return {};
    }
    if (s.selected_version != "1.7.10" && s.selected_version != "1.8.9") {
        s.selected_version = "1.8.9";
    }
    s.ram_mb = std::clamp(s.ram_mb, 512u, 32768u);
    return s;
}

void Settings::save() const {
    json::Value v = json::Value::object();
    visit_settings(*this, [&](const char* key, const auto& field) { v.set(key, to_json(field)); });
    save_config("settings.json", v);
}

void Settings::reset_game() {
    Settings def;
    ram_mb = def.ram_mb;
    preallocate = def.preallocate;
    res_width = def.res_width;
    res_height = def.res_height;
    fullscreen = def.fullscreen;
    intel_perf_flag = def.intel_perf_flag;
    jvm_args = def.jvm_args;
    on_game_error = def.on_game_error;
    on_game_crash = def.on_game_crash;
    pre_launch_cmd = def.pre_launch_cmd;
    wrapper_cmd = def.wrapper_cmd;
    post_exit_cmd = def.post_exit_cmd;
    save();
}

std::string Settings::active_game_dir() const {
    return text::trim(game_dir).empty() ? paths::game_dir() : game_dir;
}

std::string Settings::active_assets_dir() const {
    bool custom = !text::trim(downloads_dir).empty() && !text::iequals(downloads_dir, paths::downloads_dir());
    return custom ? files::join(downloads_dir, "assets") : paths::assets_dir();
}

std::string Settings::active_java_dir() const {
    return files::join(text::trim(jre_dir).empty() ? paths::jre_dir() : jre_dir, "java8");
}

void Settings::reset_launcher() {
    Settings def;
    on_game_launch = def.on_game_launch;
    on_game_close = def.on_game_close;
    discord_rpc = def.discord_rpc;
    on_system_startup = def.on_system_startup;
    deep_link_behavior = def.deep_link_behavior;
    deep_link_version = def.deep_link_version;
    game_dir = def.game_dir;
    downloads_dir = def.downloads_dir;
    jre_dir = def.jre_dir;
    save();
}

std::vector<ServerEntry> load_servers() {
    auto v = load_config("servers.json");
    if (!v || !v->is_array()) {
        return {};
    }
    std::vector<ServerEntry> out;
    for (const json::Value& item : v->items()) {
        ServerEntry entry;
        if (!read_value(item["name"], entry.name) || !read_value(item["address"], entry.address)) {
            return {};
        }
        const json::Value& online = item["online"];
        if (!online.is_null()) {
            uint32_t n = 0;
            if (!read_value(online, n)) {
                return {};
            }
            entry.online = n;
        }
        out.push_back(std::move(entry));
    }
    return out;
}

void save_servers(const std::vector<ServerEntry>& list) {
    json::Value v = json::Value::array();
    for (const ServerEntry& s : list) {
        v.push(json::Value::object({
            {"name", s.name},
            {"address", s.address},
            {"online", s.online ? json::Value(*s.online) : json::Value()},
        }));
    }
    save_config("servers.json", v);
}