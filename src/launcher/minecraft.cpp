#include "launcher/minecraft.h"

#include "launcher/auth.h"
#include "launcher/http.h"
#include "launcher/jre.h"
#include "launcher/mod_updater.h"
#include "launcher/options_sync.h"
#include "launcher/process.h"
#include "launcher/servers.h"
#include "launcher/sha.h"
#include "launcher/updater.h"
#include "shared/files.h"
#include "shared/paths.h"
#include "shared/version.h"
#include "shared/zip.h"

namespace minecraft {

namespace {

using mod_updater::Component;

constexpr char MANIFEST_URL[] = "https://piston-meta.mojang.com/mc/game/version_manifest_v2.json";

constexpr char LOG_CONFIG[] = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Configuration status="WARN">
    <Appenders>
        <Console name="SysOut" target="SYSTEM_OUT">
            <PatternLayout pattern="[%d{HH:mm:ss}] [%t/%level]: %msg%n" />
        </Console>
        <RollingRandomAccessFile name="File" fileName="logs/latest.log" filePattern="logs/%d{yyyy-MM-dd}-%i.log.gz">
            <PatternLayout pattern="[%d{HH:mm:ss}] [%t/%level]: %msg%n" />
            <Policies>
                <TimeBasedTriggeringPolicy />
                <OnStartupTriggeringPolicy />
            </Policies>
        </RollingRandomAccessFile>
    </Appenders>
    <Loggers>
        <Root level="info">
            <filters>
                <MarkerFilter marker="NETWORK_PACKETS" onMatch="DENY" onMismatch="NEUTRAL" />
                <RegexFilter regex="(?s).*\$\{[^}]*\}.*" onMatch="DENY" onMismatch="NEUTRAL" />
                <RegexFilter regex="(?s).*Session ID is.*" onMatch="DENY" onMismatch="NEUTRAL" />
                <RegexFilter regex="@Mixin target .* is public in .* and should be specified in value" onMatch="DENY" onMismatch="NEUTRAL" />
            </filters>
            <AppenderRef ref="SysOut" />
            <AppenderRef ref="File" />
        </Root>
    </Loggers>
</Configuration>)xml";

bool rule_allows_windows(const json::Value& rules) {
    if (!rules.is_array()) {
        return true;
    }
    bool allow = false;
    for (const json::Value& r : rules.items()) {
        const json::Value& os_name = r["os"]["name"];
        if (!os_name.is_string() || os_name.str() == "windows") {
            allow = r["action"].str("disallow") == "allow";
        }
    }
    return allow;
}

std::string find_debug_dir() {
    if (updater::is_installed_copy()) {
        return {};
    }
    for (const std::string& dir : files::ancestor_dirs(files::self_exe(), 4)) {
        if (files::is_dir(files::join(dir, "mod")) && files::is_dir(files::join(dir, "builds"))) {
            std::string dbg = files::join(dir, "debugging");
            files::create_dirs(dbg);
            return dbg;
        }
    }
    return {};
}

std::string ensure_file(const std::string& path, const std::string& url, const std::string& expected_sha1, const http::Progress& progress = {}) {
    if (files::exists(path)) {
        if (expected_sha1.empty()) {
            return {};
        }
        auto cur = files::read(path);
        if (cur && text::iequals(sha1_hex(*cur), expected_sha1)) {
            return {};
        }
    }
    auto bytes = http::get_bytes(url, progress);
    if (!bytes) {
        return bytes.error;
    }
    if (!expected_sha1.empty() && !text::iequals(sha1_hex(*bytes), expected_sha1)) {
        return "SHA-1 mismatch for " + path;
    }
    if (auto parent = files::parent(path)) {
        if (DWORD err = files::create_dirs(*parent)) {
            return files::os_error(err);
        }
    }
    return files::write_atomic(path, *bytes) ? std::string() : "Could not save " + path;
}

uint64_t system_time() {
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    return (static_cast<uint64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
}

std::string newest_file(const std::string& dir, const char* pattern, uint64_t since) {
    std::string newest;
    WIN32_FIND_DATAW fd;
    HANDLE find = FindFirstFileW(files::native(files::join(dir, pattern)).c_str(), &fd);
    if (find == INVALID_HANDLE_VALUE) {
        return newest;
    }
    do {
        uint64_t written = (static_cast<uint64_t>(fd.ftLastWriteTime.dwHighDateTime) << 32) | fd.ftLastWriteTime.dwLowDateTime;
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && written >= since) {
            since = written;
            newest = files::join(dir, narrow(fd.cFileName));
        }
    } while (FindNextFileW(find, &fd));
    FindClose(find);
    return newest;
}

void run_custom_cmd(const std::string& cmd, const std::string& version_id, const std::string& game_dir) {
    std::string trimmed(text::trim(cmd));
    if (trimmed.empty()) {
        return;
    }
    ProcessSpec spec;
    spec.program = "cmd";
    spec.args = {"/C", trimmed};
    spec.env = {{"INST_ID", version_id}, {"INST_DIR", game_dir}, {"INST_NAME", "Com " + version_id}};
    if (auto process = spawn_process(spec)) {
        wait_process(*process);
    }
}

const char* mod_tweaker(const std::string& version_id) {
    return version_id == "1.8.9" ? "dev.elistrr.com.tweak.v1_8_9.ComTweaker" : "dev.elistrr.com.tweak.v1_7_10.ComTweaker";
}

const char* optimizer_tweaker(const std::string& version_id) {
    return version_id == "1.8.9" ? "dev.elistrr.optimizer.tweak.v1_8_9.OptimizerTweaker" : "dev.elistrr.optimizer.tweak.v1_7_10.OptimizerTweaker";
}

struct Stage {
    float from;
    float to;
};

constexpr Stage STAGE_SESSION = {0.0f, 0.03f};
constexpr Stage STAGE_JAVA = {0.03f, 0.2f};
constexpr Stage STAGE_VERSION = {0.2f, 0.22f};
constexpr Stage STAGE_CLIENT = {0.22f, 0.3f};
constexpr Stage STAGE_LIBRARIES = {0.3f, 0.42f};
constexpr Stage STAGE_ASSETS = {0.42f, 0.92f};
constexpr Stage STAGE_MOD = {0.92f, 0.95f};
constexpr Stage STAGE_OPTIMIZER = {0.95f, 0.98f};
constexpr Stage STAGE_START = {0.98f, 1.0f};
constexpr float PROGRESS_STEP = 0.002f;
constexpr size_t ASSET_DOWNLOADS = 8;

class LaunchJob {
public:
    LaunchJob(LaunchRequest request, const EventChannel& tx)
        : id_(std::move(request.version_id)),
          settings_(std::move(request.settings)),
          account_(std::move(request.account)),
          server_addr_(std::move(request.server_addr)),
          tx_(tx) {}

    void run() {
        if (DWORD err = paths::ensure_data_layout()) {
            fail("Data folder error: " + files::os_error(err));
            return;
        }
        if (!write_log_config() || !refresh_session() || !prepare_java() || !load_version_json() || !download_client() || !download_libraries()) {
            return;
        }
        download_assets();
        prepare_tweakers();
        if (id_ == "1.7.10" && !has_mod_) {
            fail("Com-Mod is missing. 1.7.10 needs it to keep its worlds separate. Check your internet connection and try again.");
            return;
        }
        prepare_game_dir();
        std::vector<std::string> args = build_args();
        status(STAGE_START, "Starting Minecraft " + id_, 1.0f);
        start_and_wait(args);
    }

private:
    void status(Stage stage, const std::string& text, float part) {
        float progress = std::max(stage.from + (stage.to - stage.from) * part, progress_);
        if (text == status_ && progress - progress_ < PROGRESS_STEP) {
            return;
        }
        status_ = text;
        progress_ = progress;
        tx_.send(events::Status{text, progress});
    }

    bool fail(const std::string& message) const {
        tx_.send(events::GameState{HeroState::Error, message, {}});
        return false;
    }

    bool write_log_config() {
        log_config_ = files::join(paths::config_dir(), "log4j2.xml");
        DWORD err = files::write(log_config_, std::string_view(LOG_CONFIG));
        return err == ERROR_SUCCESS || fail("Log config error: " + files::os_error(err));
    }

    bool refresh_session() {
        if (account_.refresh_token.empty()) {
            return true;
        }
        status(STAGE_SESSION, "Checking your account", 0.0f);
        auto fresh = auth::refresh_account(account_);
        if (!fresh && fresh.offline) {
            offline_ = true;
            tx_.send(events::Toast{"Starting offline", "Servers may not work until your connection is back."});
            return true;
        }
        if (!fresh) {
            return fail(fresh.error);
        }
        account_ = *fresh;
        tx_.send(events::MsTokenRefreshed{account_});
        return true;
    }

    bool prepare_java() {
        auto exe = ensure_jre8(settings_.active_java_dir(), [this](const std::string& text, float part) { status(STAGE_JAVA, text, part); });
        if (!exe) {
            return fail("Java 8 is not ready. " + exe.error);
        }
        java_exe_ = *exe;
        return true;
    }

    Result<json::Value> fetch_version_json() const {
        using R = Result<json::Value>;
        auto manifest = http::get_json(MANIFEST_URL);
        if (!manifest) {
            return R::fail_from(manifest);
        }
        std::string url;
        for (const json::Value& entry : manifest->value["versions"].items()) {
            if (entry["id"].str() == id_) {
                url = entry["url"].str();
                break;
            }
        }
        if (manifest->status != 200 || url.empty()) {
            return R::fail("Version " + id_ + " was not found in Mojang's version list.");
        }
        auto res = http::get_json(url);
        if (!res) {
            return R::fail_from(res);
        }
        if (res->status != 200 || !is_version_json(res->value)) {
            return R::fail("Could not download the version details of " + id_ + ".");
        }
        return std::move(res->value);
    }

    static bool is_version_json(const json::Value& v) { return v["mainClass"].is_string() && v["libraries"].is_array(); }

    bool load_version_json() {
        ver_dir_ = files::join(paths::versions_dir(), id_);
        std::string json_path = files::join(ver_dir_, id_ + ".json");
        std::string error = "No internet connection.";
        if (!offline_) {
            status(STAGE_VERSION, "Checking Minecraft " + id_, 0.0f);
            if (auto fetched = fetch_version_json()) {
                ver_json_ = std::move(*fetched);
                files::create_dirs(ver_dir_);
                files::write_atomic(json_path, json::dump_pretty(ver_json_));
                return true;
            } else {
                error = fetched.error;
                offline_ = fetched.offline;
            }
        }
        auto cached = files::read_text(json_path);
        auto parsed = cached ? json::parse(*cached).value : std::nullopt;
        if (!parsed || !is_version_json(*parsed)) {
            return fail(error + " Start " + id_ + " once with internet, after that it also works offline.");
        }
        ver_json_ = std::move(*parsed);
        return true;
    }

    bool download_client() {
        client_jar_ = files::join(ver_dir_, id_ + ".jar");
        const json::Value& client = ver_json_["downloads"]["client"];
        if (!client["url"].is_string()) {
            return true;
        }
        status(STAGE_CLIENT, "Checking Minecraft " + id_, 0.0f);
        std::string err = ensure_file(client_jar_, client["url"].str(), client["sha1"].str(), [this](uint64_t done, uint64_t total) {
            status(STAGE_CLIENT, "Downloading Minecraft " + id_, http::part(done, total));
        });
        return err.empty() || fail(err);
    }

    std::string library_path(const json::Value& artifact) const {
        return files::join(paths::libraries_dir(), text::replace_all(artifact["path"].str(), "/", "\\"));
    }

    static bool downloadable(const json::Value& artifact) {
        return !artifact["path"].str().empty() && !artifact["url"].str().empty();
    }

    bool download_libraries() {
        natives_dir_ = files::join(ver_dir_, "natives");
        files::create_dirs(natives_dir_);
        const auto& libs = ver_json_["libraries"].items();
        for (size_t i = 0; i < libs.size(); ++i) {
            const json::Value& lib = libs[i];
            if (!rule_allows_windows(lib["rules"])) {
                continue;
            }
            status(STAGE_LIBRARIES, "Checking libraries " + std::to_string(i + 1) + " of " + std::to_string(libs.size()), http::part(i, libs.size()));
            const json::Value& artifact = lib["downloads"]["artifact"];
            if (downloadable(artifact)) {
                std::string path = library_path(artifact);
                std::string err = ensure_file(path, artifact["url"].str(), artifact["sha1"].str());
                if (!err.empty()) {
                    return fail(err);
                }
                classpath_.push_back(path);
            }
            if (lib["natives"]["windows"].is_string()) {
                std::string key = text::replace_all(lib["natives"]["windows"].str(), "${arch}", "64");
                extract_natives(lib["downloads"]["classifiers"][key]);
            }
        }
        classpath_.push_back(client_jar_);
        return true;
    }

    void extract_natives(const json::Value& artifact) const {
        if (!downloadable(artifact)) {
            return;
        }
        std::string path = library_path(artifact);
        if (!ensure_file(path, artifact["url"].str(), artifact["sha1"].str()).empty()) {
            return;
        }
        if (auto data = files::read(path)) {
            zip::extract(*data, natives_dir_, [](const std::string& name) {
                return name.starts_with("META-INF/") ? std::nullopt : std::optional(name);
            });
        }
    }

    void download_assets() {
        const json::Value& index = ver_json_["assetIndex"];
        asset_index_ = index["id"].str(id_);
        if (index["url"].str().empty()) {
            return;
        }
        std::string index_path = files::join(settings_.active_assets_dir(), "indexes\\" + asset_index_ + ".json");
        status(STAGE_ASSETS, "Checking assets", 0.0f);
        if (!ensure_file(index_path, index["url"].str(), index["sha1"].str()).empty()) {
            return;
        }
        auto raw = files::read_text(index_path);
        auto parsed = raw ? json::parse(*raw).value : std::nullopt;
        if (!parsed) {
            return;
        }
        std::string objects_dir = files::join(settings_.active_assets_dir(), "objects");
        const auto& objects = (*parsed)["objects"].fields();
        std::set<std::string> missing;
        for (const auto& object : objects) {
            std::string hash = object.second["hash"].str();
            if (!offline_ && hash.size() >= 2 && !files::exists(asset_path(objects_dir, hash))) {
                missing.insert(std::move(hash));
            }
        }
        download_objects(objects_dir, {missing.begin(), missing.end()}, objects.size());
    }

    static std::string asset_path(const std::string& objects_dir, const std::string& hash) {
        return files::join(files::join(objects_dir, hash.substr(0, 2)), hash);
    }

    void download_objects(const std::string& objects_dir, const std::vector<std::string>& hashes, size_t total) {
        std::mutex mutex;
        std::condition_variable changed;
        std::atomic<size_t> next = 0;
        size_t finished = 0;
        auto work = [&] {
            for (size_t i = next++; i < hashes.size(); i = next++) {
                const std::string& hash = hashes[i];
                ensure_file(asset_path(objects_dir, hash), "https://resources.download.minecraft.net/" + hash.substr(0, 2) + "/" + hash, hash);
                std::lock_guard lock(mutex);
                ++finished;
                changed.notify_one();
            }
        };
        std::vector<std::jthread> workers;
        for (size_t i = 0; i < std::min(ASSET_DOWNLOADS, hashes.size()); ++i) {
            workers.emplace_back(work);
        }
        size_t present = total - std::min(total, hashes.size());
        for (size_t shown = 0; shown < hashes.size();) {
            size_t done = present + shown;
            status(STAGE_ASSETS, "Downloading assets " + std::to_string(done + 1) + " of " + std::to_string(total), http::part(done, total));
            std::unique_lock lock(mutex);
            changed.wait(lock, [&] { return finished > shown; });
            shown = finished;
        }
    }

    bool on_classpath(const std::string& path) const {
        return std::find(classpath_.begin(), classpath_.end(), path) != classpath_.end();
    }

    void prepare_tweakers() {
        auto mod_jar = mod_updater::ensure_jar(Component::Mod, id_, [this](const std::string& text, float part) { status(STAGE_MOD, text, part); });
        auto optimizer_jar = mod_updater::ensure_jar(Component::Optimizer, id_, [this](const std::string& text, float part) { status(STAGE_OPTIMIZER, text, part); });
        main_class_ = ver_json_["mainClass"].str("net.minecraft.client.main.Main");
        if (mod_jar || optimizer_jar) {
            std::string wrapper = files::join(paths::libraries_dir(), version::LAUNCHWRAPPER_REL_PATH);
            status(STAGE_START, "Checking LaunchWrapper", 0.0f);
            if (ensure_file(wrapper, version::LAUNCHWRAPPER_URL, version::LAUNCHWRAPPER_SHA1).empty()) {
                if (!on_classpath(wrapper)) {
                    classpath_.insert(classpath_.begin(), wrapper);
                }
                if (optimizer_jar) {
                    classpath_.insert(classpath_.begin(), *optimizer_jar);
                }
                if (mod_jar) {
                    classpath_.insert(classpath_.begin(), *mod_jar);
                    tweaks_.push_back(mod_tweaker(id_));
                }
                if (optimizer_jar) {
                    tweaks_.push_back(optimizer_tweaker(id_));
                }
                has_mod_ = mod_jar.has_value();
                main_class_ = "net.minecraft.launchwrapper.Launch";
            }
        }
        if (id_ == "1.7.10") {
            std::string jna = files::join(paths::libraries_dir(), version::JNA_REL_PATH);
            if (ensure_file(jna, version::JNA_URL, version::JNA_SHA1).empty() && !on_classpath(jna)) {
                classpath_.push_back(jna);
            }
        }
    }

    void prepare_game_dir() {
        game_dir_ = settings_.active_game_dir();
        files::create_dirs(game_dir_);
        options_sync::prepare(game_dir_, id_);
        run_custom_cmd(settings_.pre_launch_cmd, id_, game_dir_);
        debug_dir_ = find_debug_dir();
    }

    std::string joined_classpath() const {
        std::string out;
        for (const std::string& p : classpath_) {
            out += out.empty() ? p : ";" + p;
        }
        return out;
    }

    std::vector<std::string> build_args() const {
        std::vector<std::string> args;
        std::string ram = std::to_string(std::max(settings_.ram_mb, 512u)) + "M";
        args.push_back("-Xmx" + ram);
        if (settings_.preallocate) {
            args.push_back("-Xms" + ram);
        }
        if (settings_.g1_gc) {
            args.push_back("-XX:+UseG1GC");
        }
        for (std::string& tok : text::split_whitespace(settings_.jvm_args)) {
            args.push_back(std::move(tok));
        }
        args.push_back("-Dlog4j.configurationFile=" + log_config_);
        args.push_back(std::string("-Dcom.launcher.version=") + version::APP_VERSION);
        args.push_back("-Dcom.mc.version=" + id_);
        if (settings_.fullscreen && has_mod_) {
            args.push_back("-Dorg.lwjgl.opengl.Window.undecorated=true");
        }
        if (auto tag = mod_updater::read_installed_tag(Component::Mod, id_)) {
            args.push_back("-Dcom.mod.version=" + *tag);
        }
        if (auto tag = mod_updater::read_installed_tag(Component::Optimizer, id_)) {
            args.push_back("-Dcom.optimizer.version=" + *tag);
        }
        args.push_back("-Dcom.account.name=" + account_.username);
        args.push_back("-Dcom.account.uuid=" + account_.uuid);
        std::string avatar = files::join(paths::avatars_dir(), account_.uuid + ".bgra");
        if (files::is_file(avatar)) {
            args.push_back("-Dcom.avatar.path=" + avatar);
        }
        if (!debug_dir_.empty()) {
            args.push_back("-Dcom.debug.log=" + files::join(debug_dir_, "com-mod-" + id_ + ".log"));
            args.push_back("-Dcom.optimizer.log=" + files::join(debug_dir_, "com-optimizer-" + id_ + ".log"));
        }
        args.push_back("-Djava.library.path=" + natives_dir_);
        args.push_back("-cp");
        args.push_back(joined_classpath());
        args.push_back(main_class_);
        add_game_args(args);
        return args;
    }

    void add_game_args(std::vector<std::string>& args) const {
        std::string filled = ver_json_["minecraftArguments"].str();
        const std::pair<const char*, std::string> tokens[] = {
            {"${auth_player_name}", account_.username},
            {"${version_name}", id_},
            {"${game_directory}", game_dir_},
            {"${assets_root}", settings_.active_assets_dir()},
            {"${assets_index_name}", asset_index_},
            {"${auth_uuid}", account_.uuid},
            {"${auth_access_token}", account_.access_token},
            {"${user_properties}", "{}"},
            {"${user_type}", "msa"},
        };
        for (std::string& tok : text::split_whitespace(filled)) {
            for (const auto& [name, value] : tokens) {
                tok = text::replace_all(std::move(tok), name, value);
            }
            args.push_back(std::move(tok));
        }
        for (const char* tweak : tweaks_) {
            args.push_back("--tweakClass");
            args.push_back(tweak);
        }
        if (settings_.fullscreen && !has_mod_) {
            args.push_back("--fullscreen");
        } else {
            bool borderless = settings_.fullscreen;
            args.push_back("--width");
            args.push_back(borderless ? std::to_string(std::max(GetSystemMetrics(SM_CXSCREEN), 640)) : std::to_string(std::max(settings_.res_width, 320u)));
            args.push_back("--height");
            args.push_back(borderless ? std::to_string(std::max(GetSystemMetrics(SM_CYSCREEN), 480)) : std::to_string(std::max(settings_.res_height, 240u)));
        }
        if (server_addr_) {
            servers::HostPort target = servers::resolve(*server_addr_);
            args.push_back("--server");
            args.push_back(target.host);
            args.push_back("--port");
            args.push_back(std::to_string(target.port));
        }
    }

    void start_and_wait(const std::vector<std::string>& args) const {
        std::string java = java_exe_;
        if (auto bin = files::parent(java_exe_)) {
            std::string javaw = files::join(*bin, "javaw.exe");
            java = files::is_file(javaw) ? javaw : java;
        }
        ProcessSpec spec;
        spec.program = text::trim(settings_.wrapper_cmd);
        if (spec.program.empty()) {
            spec.program = java;
        } else {
            spec.args.push_back(java);
        }
        spec.args.insert(spec.args.end(), args.begin(), args.end());
        spec.cwd = game_dir_;
        spec.flags = CREATE_NO_WINDOW;
        spec.redirect = true;
        if (!debug_dir_.empty()) {
            spec.output_file = files::join(debug_dir_, "mc-" + id_ + ".log");
        }
        auto process = spawn_process(spec);
        if (!process) {
            fail("Could not start Java. " + process.error);
            return;
        }
        uint64_t started = system_time();
        tx_.send(events::GameState{HeroState::Running, {}, {}});
        DWORD code = wait_process(*process);
        run_custom_cmd(settings_.post_exit_cmd, id_, game_dir_);
        if (code == 0) {
            tx_.send(events::GameState{HeroState::Idle, {}, {}});
            return;
        }
        std::string report = newest_file(files::join(game_dir_, "crash-reports"), "*.txt", started);
        if (report.empty()) {
            report = newest_file(game_dir_, "hs_err_pid*.log", started);
        }
        if (!report.empty()) {
            tx_.send(events::GameState{HeroState::Crashed, "Minecraft " + id_ + " crashed.", report});
            return;
        }
        std::string log = newest_file(files::join(game_dir_, "logs"), "latest.log", started);
        tx_.send(events::GameState{HeroState::Error, "Minecraft " + id_ + " closed with an error.", log});
    }

    std::string id_;
    Settings settings_;
    Account account_;
    std::optional<std::string> server_addr_;
    const EventChannel& tx_;

    std::string status_;
    float progress_ = 0.0f;
    std::string log_config_;
    std::string java_exe_;
    std::string ver_dir_;
    std::string natives_dir_;
    std::string client_jar_;
    std::string game_dir_;
    std::string debug_dir_;
    std::string asset_index_;
    std::string main_class_;
    json::Value ver_json_;
    std::vector<std::string> classpath_;
    std::vector<const char*> tweaks_;
    bool has_mod_ = false;
    bool offline_ = false;
};

}

void run_launch(LaunchRequest request, const EventChannel& tx) {
    LaunchJob(std::move(request), tx).run();
}

void spawn_launch(LaunchRequest request, EventChannel tx) {
    std::thread([request = std::move(request), tx = std::move(tx)]() mutable { run_launch(std::move(request), tx); }).detach();
}

}