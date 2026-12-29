#include "launcher/integration.h"

#include "launcher/updater.h"
#include "shared/files.h"
#include "shared/system.h"
#include "shared/version.h"

namespace integration {

namespace {

constexpr char STARTUP_ARG[] = "--startup";
constexpr uint8_t KEEP_CLOSED = 2;

std::string quoted_exe() {
    return "\"" + files::self_exe() + "\"";
}

int hex_digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

std::string percent_decode(std::string_view s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        int hi = s[i] == '%' && i + 2 < s.size() ? hex_digit(s[i + 1]) : -1;
        int lo = hi >= 0 ? hex_digit(s[i + 2]) : -1;
        if (lo >= 0) {
            out.push_back(static_cast<char>(hi * 16 + lo));
            i += 2;
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}

bool is_server_address(std::string_view s) {
    if (s.empty() || s.size() > 255 || s.front() == '-') {
        return false;
    }
    return std::all_of(s.begin(), s.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_' || c == ':';
    });
}

bool other_copy_registered(const std::string& command) {
    if (command.size() < 2 || command.front() != '"') {
        return false;
    }
    std::string exe = command.substr(1, command.find('"', 1) - 1);
    return !text::iequals(exe, files::self_exe()) && files::is_file(exe);
}

}

StartArgs parse_command_line() {
    StartArgs out;
    int count = 0;
    wchar_t** args = CommandLineToArgvW(GetCommandLineW(), &count);
    for (int i = 1; args && i < count; ++i) {
        std::string arg = narrow(args[i]);
        if (arg == STARTUP_ARG) {
            out.system_startup = true;
        } else if (text::lower(arg).starts_with(std::string(version::URL_SCHEME) + ":")) {
            out.link = arg;
        }
    }
    LocalFree(args);
    return out;
}

std::optional<DeepLink> parse_link(std::string_view link) {
    std::string prefix = std::string(version::URL_SCHEME) + "://launch";
    if (!text::lower(link).starts_with(prefix)) {
        return std::nullopt;
    }
    std::string_view rest = link.substr(prefix.size());
    if (rest.starts_with('/')) {
        rest.remove_prefix(1);
    }
    if (!rest.empty() && rest.front() != '?') {
        return std::nullopt;
    }
    DeepLink out;
    while (!rest.empty()) {
        rest.remove_prefix(1);
        std::string_view field = rest.substr(0, rest.find('&'));
        rest.remove_prefix(field.size());
        size_t eq = field.find('=');
        if (eq == std::string_view::npos) {
            continue;
        }
        std::string value = percent_decode(field.substr(eq + 1));
        if (field.substr(0, eq) == "version") {
            if (value != "1.8.9" && value != "1.7.10") {
                return std::nullopt;
            }
            out.version = value;
        } else if (field.substr(0, eq) == "server") {
            if (!is_server_address(value)) {
                return std::nullopt;
            }
            out.server = value;
        }
    }
    return out;
}

void register_links() {
    std::string key = version::URL_SCHEME_REG_KEY;
    std::string command_key = key + "\\shell\\open\\command";
    if (!updater::is_installed_copy() && other_copy_registered(registry::read_sz(HKEY_CURRENT_USER, command_key.c_str(), ""))) {
        return;
    }
    registry::write_sz(HKEY_CURRENT_USER, key.c_str(), "", std::string("URL:") + version::APP_NAME);
    registry::write_sz(HKEY_CURRENT_USER, key.c_str(), "URL Protocol", "");
    registry::write_sz(HKEY_CURRENT_USER, command_key.c_str(), "", quoted_exe() + " \"%1\"");
}

void sync_startup(const Settings& settings) {
    if (settings.on_system_startup >= KEEP_CLOSED) {
        registry::remove_value(HKEY_CURRENT_USER, version::RUN_REG_KEY, version::RUN_VALUE_NAME);
        return;
    }
    registry::write_sz(HKEY_CURRENT_USER, version::RUN_REG_KEY, version::RUN_VALUE_NAME, quoted_exe() + " " + STARTUP_ARG);
}

}