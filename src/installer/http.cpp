#include "installer/http.h"

namespace {

constexpr size_t MAX_BODY = 2 * 1024 * 1024;

struct HandleCloser {
    using pointer = HINTERNET;
    void operator()(HINTERNET h) const { WinHttpCloseHandle(h); }
};

using Handle = std::unique_ptr<HINTERNET, HandleCloser>;

bool is_utf8(const std::string& s) {
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()), nullptr, 0) > 0;
}

Result<std::string> fetch_https_text(const wchar_t* host, const wchar_t* path) {
    using R = Result<std::string>;
    Handle session(WinHttpOpen(L"Com-Installer", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0));
    if (!session) {
        return R::fail("Could not initialize WinHTTP.");
    }
    Handle connect(WinHttpConnect(session.get(), host, 443, 0));
    if (!connect) {
        return R::fail("Could not connect to GitHub.");
    }
    Handle req(WinHttpOpenRequest(connect.get(), L"GET", path, nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE | WINHTTP_FLAG_REFRESH));
    if (!req) {
        return R::fail("Could not open HTTPS request.");
    }
    if (!WinHttpSendRequest(req.get(), nullptr, 0, nullptr, 0, 0, 0) || !WinHttpReceiveResponse(req.get(), nullptr)) {
        return R::fail("No internet connection or GitHub could not be reached.");
    }
    DWORD status = 0;
    DWORD status_len = sizeof(status);
    if (!WinHttpQueryHeaders(req.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &status_len, nullptr) || status != 200) {
        return R::fail("GitHub returned HTTP status " + std::to_string(status) + ".");
    }
    std::string body;
    while (body.size() <= MAX_BODY) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(req.get(), &avail) || avail == 0) {
            break;
        }
        std::string chunk(avail, '\0');
        DWORD got = 0;
        if (!WinHttpReadData(req.get(), chunk.data(), avail, &got) || got == 0) {
            break;
        }
        body.append(chunk, 0, got);
    }
    if (body.empty()) {
        return R::fail("Downloaded license file was empty.");
    }
    if (!is_utf8(body)) {
        return R::fail("Downloaded license file was not valid UTF-8.");
    }
    return body;
}

}

Result<std::string> fetch_license() {
    return fetch_https_text(L"raw.githubusercontent.com", L"/elistrrdev/Com/main/LICENSE");
}