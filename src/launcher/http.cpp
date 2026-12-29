#include "launcher/http.h"

namespace http {

namespace {

struct HandleCloser {
    using pointer = HINTERNET;
    void operator()(HINTERNET h) const { WinHttpCloseHandle(h); }
};

using Handle = std::unique_ptr<HINTERNET, HandleCloser>;

struct ParsedUrl {
    std::string host;
    std::string path;
    INTERNET_PORT port = 0;
    bool secure = false;
};

std::optional<ParsedUrl> parse_url(std::string_view url) {
    ParsedUrl out;
    if (url.starts_with("https://")) {
        out.secure = true;
        url.remove_prefix(8);
    } else if (url.starts_with("http://")) {
        url.remove_prefix(7);
    } else {
        return std::nullopt;
    }
    size_t slash = url.find('/');
    std::string_view authority = url.substr(0, slash);
    out.path = slash == std::string_view::npos ? "/" : std::string(url.substr(slash));
    size_t colon = authority.rfind(':');
    if (colon == std::string_view::npos) {
        out.host = authority;
        out.port = out.secure ? 443 : 80;
        return out;
    }
    auto port = text::parse_u32(authority.substr(colon + 1));
    if (!port || *port > 65535) {
        return std::nullopt;
    }
    out.host = authority.substr(0, colon);
    out.port = static_cast<INTERNET_PORT>(*port);
    return out;
}

std::string_view view(const Bytes& b) {
    return {reinterpret_cast<const char*>(b.data()), b.size()};
}

Result<JsonResponse> lenient(Result<Response> res) {
    if (!res) {
        return Result<JsonResponse>::fail_from(res);
    }
    auto val = json::parse(view(res->body));
    return JsonResponse{res->status, val ? std::move(*val) : json::Value()};
}

}

Result<Response> request(const wchar_t* method, const std::string& url, const char* content_type, std::string_view body, const std::string& bearer, const Progress& progress) {
    using R = Result<Response>;
    auto parsed = parse_url(url);
    if (!parsed) {
        return R::fail("Invalid URL: " + url);
    }
    std::string headers = "Accept: application/json, */*\r\n";
    if (content_type) {
        headers += "Content-Type: " + std::string(content_type) + "\r\n";
    }
    if (!bearer.empty()) {
        headers += "Authorization: Bearer " + bearer + "\r\n";
    }
    std::wstring headers_w = wide(headers);

    Handle session(WinHttpOpen(L"Com-Client", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0));
    if (!session) {
        return R::fail("WinHttpOpen failed");
    }
    WinHttpSetTimeouts(session.get(), 10000, 10000, 20000, 60000);

    Handle connect(WinHttpConnect(session.get(), wide(parsed->host).c_str(), parsed->port, 0));
    if (!connect) {
        return R::fail_offline("Could not connect to " + parsed->host);
    }

    DWORD flags = WINHTTP_FLAG_REFRESH | (parsed->secure ? WINHTTP_FLAG_SECURE : 0);
    Handle req(WinHttpOpenRequest(connect.get(), method, wide(parsed->path).c_str(), nullptr, nullptr, nullptr, flags));
    if (!req) {
        return R::fail("WinHttpOpenRequest failed");
    }

    void* data = body.empty() ? WINHTTP_NO_REQUEST_DATA : const_cast<char*>(body.data());
    DWORD len = static_cast<DWORD>(body.size());
    if (!WinHttpSendRequest(req.get(), headers_w.c_str(), static_cast<DWORD>(headers_w.size()), data, len, len, 0) || !WinHttpReceiveResponse(req.get(), nullptr)) {
        return R::fail_offline("No connection to " + parsed->host + ".");
    }

    DWORD status = 0;
    DWORD status_len = sizeof(status);
    WinHttpQueryHeaders(req.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &status_len, nullptr);

    DWORD expected = 0;
    DWORD expected_len = sizeof(expected);
    bool sized = WinHttpQueryHeaders(req.get(), WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &expected, &expected_len, nullptr) != 0;
    auto cut_off = [&] { return R::fail_offline("The download from " + parsed->host + " was cut off."); };

    Response out{status, {}};
    while (true) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(req.get(), &avail)) {
            return cut_off();
        }
        if (avail == 0) {
            break;
        }
        size_t at = out.body.size();
        out.body.resize(at + avail);
        DWORD got = 0;
        if (!WinHttpReadData(req.get(), out.body.data() + at, avail, &got)) {
            return cut_off();
        }
        out.body.resize(at + got);
        if (got == 0) {
            break;
        }
        if (progress) {
            progress(out.body.size(), expected);
        }
    }
    if (sized && out.body.size() < expected) {
        return cut_off();
    }
    return out;
}

Result<Bytes> get_bytes(const std::string& url, const Progress& progress) {
    auto res = request(L"GET", url, nullptr, {}, {}, progress);
    if (!res) {
        return Result<Bytes>::fail_from(res);
    }
    if (res->status != 200) {
        return Result<Bytes>::fail("HTTP " + std::to_string(res->status) + " for " + url);
    }
    return std::move(res->body);
}

Result<JsonResponse> get_json(const std::string& url, const std::string& bearer) {
    auto res = request(L"GET", url, nullptr, {}, bearer);
    if (!res) {
        return Result<JsonResponse>::fail_from(res);
    }
    auto val = json::parse(view(res->body));
    if (!val) {
        return Result<JsonResponse>::fail("Invalid JSON: " + val.error);
    }
    return JsonResponse{res->status, std::move(*val)};
}

Result<JsonResponse> post_json(const std::string& url, const json::Value& payload) {
    return lenient(request(L"POST", url, "application/json", json::dump(payload), {}));
}

Result<JsonResponse> post_form(const std::string& url, const std::string& form) {
    return lenient(request(L"POST", url, "application/x-www-form-urlencoded", form, {}));
}

}