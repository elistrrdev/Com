#include "launcher/options_sync.h"

#include "launcher/json.h"
#include "shared/files.h"

#include <charconv>

namespace options_sync {

namespace {

using Options = std::vector<std::pair<std::string, std::string>>;

constexpr int MAX_RENDER_DISTANCE_1_7_10 = 16;

constexpr std::string_view ONLY_1_8_9[] = {
    "useVbo",
    "allowBlockAlternatives",
    "reducedDebugInfo",
    "entityShadows",
    "useNativeTransport",
    "realmsNotifications",
    "incompatibleResourcePacks",
    "renderClouds",
    "key_key.spectatorOutlines",
};

constexpr std::string_view ONLY_1_7_10[] = {
    "advancedOpengl",
    "anisotropicFiltering",
    "showCape",
    "clouds",
};

struct State {
    Options values;
    Options given;
    std::string before;
};

std::string options_path(const std::string& game_dir) {
    return files::join(game_dir, "options.txt");
}

std::string state_path(const std::string& game_dir) {
    return files::join(game_dir, "com-options.json");
}

template <size_t N>
bool contains(const std::string_view (&keys)[N], std::string_view key) {
    return std::find(std::begin(keys), std::end(keys), key) != std::end(keys);
}

bool belongs_to(std::string_view key, const std::string& version_id) {
    if (version_id == "1.7.10") {
        return !contains(ONLY_1_8_9, key) && !key.starts_with("modelPart_");
    }
    return !contains(ONLY_1_7_10, key);
}

const std::string* find(const Options& options, std::string_view key) {
    for (const auto& [name, value] : options) {
        if (name == key) {
            return &value;
        }
    }
    return nullptr;
}

void set(Options& options, std::string_view key, std::string value) {
    for (auto& [name, current] : options) {
        if (name == key) {
            current = std::move(value);
            return;
        }
    }
    options.emplace_back(key, std::move(value));
}

std::string bytes_to_utf8(std::string_view raw) {
    std::string out;
    for (char c : raw) {
        text::append_code_point(out, static_cast<uint8_t>(c));
    }
    return out;
}

std::string utf8_to_bytes(std::string_view s) {
    std::string out;
    for (wchar_t c : wide(s)) {
        if (c < 0x100) {
            out.push_back(static_cast<char>(c));
        } else {
            char escaped[8];
            snprintf(escaped, sizeof(escaped), "\\u%04x", static_cast<unsigned>(c));
            out += escaped;
        }
    }
    return out;
}

Options parse_options(std::string_view content, bool keep_unfinished_line) {
    Options out;
    size_t start = 0;
    while (start < content.size()) {
        size_t end = content.find('\n', start);
        if (end == std::string_view::npos) {
            if (!keep_unfinished_line) {
                break;
            }
            end = content.size();
        }
        std::string_view line = content.substr(start, end - start);
        start = end + 1;
        if (line.ends_with('\r')) {
            line.remove_suffix(1);
        }
        size_t colon = line.find(':');
        if (colon != std::string_view::npos && colon > 0) {
            set(out, line.substr(0, colon), std::string(line.substr(colon + 1)));
        }
    }
    return out;
}

std::string format_options(const Options& options) {
    std::string out;
    for (const auto& [key, value] : options) {
        out += key + ":" + value + "\r\n";
    }
    return out;
}

std::optional<double> number(std::string_view s) {
    double value = 0.0;
    auto [end, err] = std::from_chars(s.data(), s.data() + s.size(), value);
    return err == std::errc() && end == s.data() + s.size() ? std::optional(value) : std::nullopt;
}

bool same_value(const std::string& a, const std::string& b) {
    if (a == b) {
        return true;
    }
    auto x = number(a);
    auto y = number(b);
    return x && y && std::abs(*x - *y) < 0.0001;
}

void apply_change(Options& values, const std::string& key, const std::string& value) {
    if (key != "clouds") {
        set(values, key, value);
        return;
    }
    const std::string* current = find(values, "renderClouds");
    if (!current || (*current != "false") != (value == "true")) {
        set(values, "renderClouds", value == "true" ? "true" : "false");
    }
}

void collect(State& state, const Options& current) {
    for (const auto& [key, value] : current) {
        const std::string* given = find(state.given, key);
        if (!given || !same_value(*given, value)) {
            apply_change(state.values, key, value);
        }
    }
}

json::Value parse_pack_list(const std::string* raw) {
    auto list = raw ? json::parse(bytes_to_utf8(*raw)).value : std::nullopt;
    return list && list->is_array() ? *list : json::Value::array();
}

void allow_enabled_packs(Options& options) {
    json::Value allowed = parse_pack_list(find(options, "incompatibleResourcePacks"));
    json::Value enabled = parse_pack_list(find(options, "resourcePacks"));
    bool changed = false;
    for (const json::Value& pack : enabled.items()) {
        const auto& items = allowed.items();
        bool known = std::any_of(items.begin(), items.end(), [&](const json::Value& item) { return item.str() == pack.str(); });
        if (pack.is_string() && !known) {
            allowed.push(pack);
            changed = true;
        }
    }
    if (changed) {
        set(options, "incompatibleResourcePacks", utf8_to_bytes(json::dump(allowed)));
    }
}

Options build(const Options& values, const std::string& version_id) {
    Options out;
    bool old_version = version_id == "1.7.10";
    for (const auto& [key, value] : values) {
        if (old_version && key == "renderClouds") {
            out.emplace_back("clouds", value == "false" ? "false" : "true");
        } else if (old_version && key == "renderDistance" && number(value).value_or(0.0) > MAX_RENDER_DISTANCE_1_7_10) {
            out.emplace_back(key, std::to_string(MAX_RENDER_DISTANCE_1_7_10));
        } else if (belongs_to(key, version_id)) {
            out.emplace_back(key, value);
        }
    }
    if (!old_version) {
        allow_enabled_packs(out);
    }
    return out;
}

json::Value to_json(const Options& options) {
    json::Value out = json::Value::object();
    for (const auto& [key, value] : options) {
        out.set(bytes_to_utf8(key), bytes_to_utf8(value));
    }
    return out;
}

Options from_json(const json::Value& object) {
    Options out;
    for (const auto& [key, value] : object.fields()) {
        if (value.is_string()) {
            set(out, utf8_to_bytes(key), utf8_to_bytes(value.str()));
        }
    }
    return out;
}

std::optional<State> load_state(const std::string& game_dir) {
    auto raw = files::read_text(state_path(game_dir));
    auto parsed = raw ? json::parse(*raw).value : std::nullopt;
    if (!parsed || !(*parsed)["values"].is_object() || !(*parsed)["given"].is_object()) {
        return std::nullopt;
    }
    return State{from_json((*parsed)["values"]), from_json((*parsed)["given"]), utf8_to_bytes((*parsed)["before"].str())};
}

bool save_state(const std::string& game_dir, const std::string& version_id, const State& state) {
    json::Value root = json::Value::object();
    root.set("version", version_id);
    root.set("values", to_json(state.values));
    root.set("given", to_json(state.given));
    root.set("before", bytes_to_utf8(state.before));
    return files::write_atomic(state_path(game_dir), json::dump_pretty(root));
}

}

void prepare(const std::string& game_dir, const std::string& version_id) {
    std::string content = files::read_text(options_path(game_dir)).value_or("");
    auto saved = load_state(game_dir);
    State state = saved.value_or(State{});
    if (!saved || content != state.before) {
        collect(state, parse_options(content, !saved));
    }
    if (state.values.empty()) {
        return;
    }
    state.given = build(state.values, version_id);
    state.before = content;
    if (save_state(game_dir, version_id, state)) {
        files::write_atomic(options_path(game_dir), format_options(state.given));
    }
}

void reset(const std::string& game_dir) {
    files::remove(state_path(game_dir));
    files::remove(options_path(game_dir));
}

}