#include "launcher/auth.h"

#include "launcher/http.h"
#include "shared/files.h"
#include "shared/image.h"
#include "shared/paths.h"
#include "shared/version.h"

namespace auth {

namespace {

constexpr size_t HEAD_BYTES = 8 * 8 * 4;

Result<Account> http_failure(const std::string& what, uint32_t status) {
    std::string message = what + " (HTTP " + std::to_string(status) + ")";
    bool temporary = status == 429 || status >= 500;
    return temporary ? Result<Account>::fail_offline(message) : Result<Account>::fail(message);
}

struct Endpoints {
    bool azure = false;
    std::string client_id;
    std::string device_url;
    std::string device_form;
    std::string token_url;
    std::string refresh_scope;
};

std::string url_encode(std::string_view s) {
    constexpr char HEX[] = "0123456789ABCDEF";
    std::string out;
    for (char c : s) {
        bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~';
        if (plain) {
            out.push_back(c);
        } else {
            uint8_t b = static_cast<uint8_t>(c);
            out.push_back('%');
            out.push_back(HEX[b >> 4]);
            out.push_back(HEX[b & 15]);
        }
    }
    return out;
}

std::string custom_azure_client_id() {
    auto raw = files::read_text(files::join(paths::config_dir(), "auth.json"));
    if (!raw) {
        return {};
    }
    auto v = json::parse(*raw);
    if (!v) {
        return {};
    }
    std::string id(text::trim((*v)["client_id"].str()));
    return text::iequals(id, version::DEFAULT_MS_CLIENT_ID) ? std::string() : id;
}

Endpoints endpoints() {
    Endpoints e;
    e.client_id = custom_azure_client_id();
    e.azure = !e.client_id.empty();
    if (e.azure) {
        e.device_url = "https://login.microsoftonline.com/consumers/oauth2/v2.0/devicecode";
        e.device_form = "client_id=" + url_encode(e.client_id) + "&scope=XboxLive.signin%20offline_access";
        e.token_url = "https://login.microsoftonline.com/consumers/oauth2/v2.0/token";
        e.refresh_scope = "XboxLive.signin offline_access";
    } else {
        e.client_id = version::DEFAULT_MS_CLIENT_ID;
        e.device_url = "https://login.live.com/oauth20_connect.srf";
        e.device_form = "client_id=" + url_encode(e.client_id) + "&scope=service%3A%3Auser.auth.xboxlive.com%3A%3AMBI_SSL&response_type=device_code";
        e.token_url = "https://login.live.com/oauth20_token.srf";
        e.refresh_scope = "service::user.auth.xboxlive.com::MBI_SSL";
    }
    return e;
}

int base64_digit(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

std::optional<std::string> base64_decode(std::string_view input) {
    std::string clean;
    for (const std::string& part : text::split_whitespace(input)) {
        clean += part;
    }
    std::string out;
    for (size_t i = 0; i + 3 < clean.size(); i += 4) {
        bool pad2 = clean[i + 2] == '=';
        bool pad3 = clean[i + 3] == '=';
        int a = base64_digit(clean[i]);
        int b = base64_digit(clean[i + 1]);
        int c = pad2 ? 0 : base64_digit(clean[i + 2]);
        int d = pad3 ? 0 : base64_digit(clean[i + 3]);
        if (a < 0 || b < 0 || c < 0 || d < 0) {
            return std::nullopt;
        }
        out.push_back(static_cast<char>((a << 2) | (b >> 4)));
        if (!pad2) {
            out.push_back(static_cast<char>((b << 4) | (c >> 2)));
        }
        if (!pad3) {
            out.push_back(static_cast<char>((c << 6) | d));
        }
    }
    return out;
}

std::optional<Bytes> composite_head_bgra(const Bytes& skin_png) {
    auto img = decode_png(skin_png);
    if (!img || img->width < 64 || img->height < 32) {
        return std::nullopt;
    }
    size_t w = img->width;
    Bytes out(HEAD_BYTES);
    for (size_t y = 0; y < 8; ++y) {
        for (size_t x = 0; x < 8; ++x) {
            const uint8_t* base = &img->rgba[((8 + y) * w + (8 + x)) * 4];
            const uint8_t* hat = &img->rgba[((8 + y) * w + (40 + x)) * 4];
            uint32_t r = base[0];
            uint32_t g = base[1];
            uint32_t b = base[2];
            uint32_t a = base[3];
            uint32_t ha = hat[3];
            if (ha > 0) {
                uint32_t inv = 255 - ha;
                r = (hat[0] * ha + r * inv + 127) / 255;
                g = (hat[1] * ha + g * inv + 127) / 255;
                b = (hat[2] * ha + b * inv + 127) / 255;
                a = 255;
            }
            uint8_t* dst = &out[(y * 8 + x) * 4];
            dst[0] = static_cast<uint8_t>((b * a + 127) / 255);
            dst[1] = static_cast<uint8_t>((g * a + 127) / 255);
            dst[2] = static_cast<uint8_t>((r * a + 127) / 255);
            dst[3] = static_cast<uint8_t>(a);
        }
    }
    return out;
}

std::string avatar_cache_path(const std::string& uuid) {
    return files::join(paths::avatars_dir(), text::replace_all(uuid, "-", "") + ".bgra");
}

std::optional<Bytes> fetch_head(const std::string& uuid) {
    auto prof = http::get_json("https://sessionserver.mojang.com/session/minecraft/profile/" + text::replace_all(uuid, "-", ""));
    if (!prof || prof->status != 200) {
        return std::nullopt;
    }
    std::string encoded;
    for (const json::Value& prop : prof->value["properties"].items()) {
        if (prop["name"].str() == "textures") {
            encoded = prop["value"].str();
            break;
        }
    }
    auto decoded = base64_decode(encoded);
    if (!decoded) {
        return std::nullopt;
    }
    auto textures = json::parse(*decoded);
    if (!textures) {
        return std::nullopt;
    }
    std::string skin_url = (*textures)["textures"]["SKIN"]["url"].str();
    auto skin = http::get_bytes(text::replace_all(skin_url, "http://", "https://"));
    return skin ? composite_head_bgra(*skin) : std::nullopt;
}

Result<Account> exchange_ms_token_for_mc(const std::string& ms_token, const std::string& refresh_token, bool azure) {
    using R = Result<Account>;
    auto xbl = http::post_json("https://user.auth.xboxlive.com/user/authenticate", json::Value::object({
        {"Properties", json::Value::object({
            {"AuthMethod", "RPS"},
            {"SiteName", "user.auth.xboxlive.com"},
            {"RpsTicket", azure ? "d=" + ms_token : ms_token},
        })},
        {"RelyingParty", "http://auth.xboxlive.com"},
        {"TokenType", "JWT"},
    }));
    if (!xbl) {
        return R::fail_from(xbl);
    }
    if (xbl->status != 200) {
        return http_failure("Xbox Live auth failed", xbl->status);
    }
    const json::Value& xbl_token = xbl->value["Token"];
    if (!xbl_token.is_string()) {
        return R::fail("Missing Xbox token");
    }
    const json::Value& xui = xbl->value["DisplayClaims"]["xui"];
    if (xui.items().empty() || !xui.items()[0]["uhs"].is_string()) {
        return R::fail("Missing Xbox UHS");
    }
    std::string uhs = xui.items()[0]["uhs"].str();

    auto xsts = http::post_json("https://xsts.auth.xboxlive.com/xsts/authorize", json::Value::object({
        {"Properties", json::Value::object({
            {"SandboxId", "RETAIL"},
            {"UserTokens", json::Value::array({xbl_token})},
        })},
        {"RelyingParty", "rp://api.minecraftservices.com/"},
        {"TokenType", "JWT"},
    }));
    if (!xsts) {
        return R::fail_from(xsts);
    }
    if (xsts->status != 200) {
        return http_failure("XSTS auth failed", xsts->status);
    }
    if (!xsts->value["Token"].is_string()) {
        return R::fail("Missing XSTS token");
    }

    auto mc = http::post_json("https://api.minecraftservices.com/authentication/login_with_xbox", json::Value::object({
        {"identityToken", "XBL3.0 x=" + uhs + ";" + xsts->value["Token"].str()},
    }));
    if (!mc) {
        return R::fail_from(mc);
    }
    if (mc->status != 200) {
        return http_failure("Minecraft auth failed", mc->status);
    }
    if (!mc->value["access_token"].is_string()) {
        return R::fail("Missing Minecraft token");
    }
    std::string mc_token = mc->value["access_token"].str();

    auto prof = http::get_json("https://api.minecraftservices.com/minecraft/profile", mc_token);
    if (!prof) {
        return R::fail_from(prof);
    }
    if (prof->status == 429 || prof->status >= 500) {
        return http_failure("Minecraft profile unavailable", prof->status);
    }
    if (prof->status != 200) {
        return R::fail("This Microsoft account does not own Minecraft Java Edition.");
    }
    if (!prof->value["name"].is_string()) {
        return R::fail("Missing username");
    }
    if (!prof->value["id"].is_string()) {
        return R::fail("Missing UUID");
    }
    return Account{prof->value["name"].str(), prof->value["id"].str(), mc_token, refresh_token};
}

void run_device_code_login(const std::atomic<uint32_t>& current, uint32_t login, const EventChannel& tx) {
    auto fail = [&](std::string message) { tx.send(events::MsAuthError{login, std::move(message)}); };
    auto wait = [&](uint64_t ms) {
        for (uint64_t until = GetTickCount64() + ms; current == login && GetTickCount64() < until;) {
            Sleep(100);
        }
        return current == login;
    };
    Endpoints ep = endpoints();

    auto code = http::post_form(ep.device_url, ep.device_form);
    if (!code) {
        return fail(code.error);
    }
    const json::Value& val = code->value;
    if (code->status != 200) {
        std::string desc = val["error_description"].str();
        if (desc.empty()) {
            return fail("Device code request failed (HTTP " + std::to_string(code->status) + ").");
        }
        return fail(desc.substr(0, desc.find_first_of("\r\n")));
    }
    std::string user_code = val["user_code"].str();
    std::string device_code = val["device_code"].str();
    uint64_t interval = std::clamp<uint64_t>(val["interval"].as_u64().value_or(5), 3, 15);
    uint64_t expires_in = val["expires_in"].as_u64().value_or(900);
    if (user_code.empty() || device_code.empty()) {
        return fail("Microsoft returned an empty device code.");
    }
    tx.send(events::MsDeviceCode{login, user_code, val["verification_uri"].str("https://www.microsoft.com/link"), static_cast<uint32_t>(expires_in)});

    std::string poll_form = "grant_type=urn:ietf:params:oauth:grant-type:device_code&client_id=" + url_encode(ep.client_id) + "&device_code=" + url_encode(device_code);
    uint64_t deadline = GetTickCount64() + expires_in * 1000;
    while (GetTickCount64() < deadline) {
        if (!wait(interval * 1000)) {
            return;
        }
        auto poll = http::post_form(ep.token_url, poll_form);
        if (!poll) {
            continue;
        }
        if (poll->status == 200) {
            auto acc = exchange_ms_token_for_mc(poll->value["access_token"].str(), poll->value["refresh_token"].str(), ep.azure);
            if (!acc) {
                return fail(acc.error);
            }
            tx.send(events::MsSignedIn{login, std::move(*acc)});
            return;
        }
        std::string err = poll->value["error"].str();
        if (err == "authorization_pending" || err == "slow_down") {
            continue;
        }
        return fail(err.empty() ? "Sign-in failed (HTTP " + std::to_string(poll->status) + ")." : err);
    }
    fail("Sign-in code expired.");
}

}

void spawn_avatar_fetch(std::string uuid, EventChannel tx) {
    auto cached = files::read(avatar_cache_path(uuid));
    if (cached && cached->size() == HEAD_BYTES) {
        tx.send(events::AvatarReady{std::move(uuid), std::move(*cached)});
        return;
    }
    std::thread([uuid = std::move(uuid), tx = std::move(tx)] {
        auto head = fetch_head(uuid);
        if (!head) {
            return;
        }
        files::create_dirs(paths::avatars_dir());
        files::write(avatar_cache_path(uuid), *head);
        tx.send(events::AvatarReady{uuid, std::move(*head)});
    }).detach();
}

void spawn_device_code_login(LoginCounter current, EventChannel tx) {
    uint32_t login = ++*current;
    std::thread([current = std::move(current), login, tx = std::move(tx)] { run_device_code_login(*current, login, tx); }).detach();
}

Result<Account> refresh_account(const Account& account) {
    using R = Result<Account>;
    if (text::trim(account.refresh_token).empty()) {
        return R::fail("Session expired. Please sign in again.");
    }
    Endpoints ep = endpoints();
    auto res = http::post_form(ep.token_url, "client_id=" + url_encode(ep.client_id) + "&scope=" + url_encode(ep.refresh_scope) + "&grant_type=refresh_token&refresh_token=" + url_encode(account.refresh_token));
    if (!res) {
        return R::fail_from(res);
    }
    if (res->status == 429 || res->status >= 500) {
        return http_failure("Microsoft sign-in is unavailable", res->status);
    }
    if (res->status != 200) {
        return R::fail("Session expired. Please sign in again.");
    }
    if (!res->value["access_token"].is_string()) {
        return R::fail("Missing refreshed Microsoft token");
    }
    std::string next = res->value["refresh_token"].str();
    return exchange_ms_token_for_mc(res->value["access_token"].str(), next.empty() ? account.refresh_token : next, ep.azure);
}

}