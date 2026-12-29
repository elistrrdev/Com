#pragma once

#include "launcher/json.h"
#include "shared/text.h"

namespace http {

using Progress = std::function<void(uint64_t done, uint64_t total)>;

inline float part(uint64_t done, uint64_t total) {
    return total == 0 ? 0.0f : std::min(static_cast<float>(done) / static_cast<float>(total), 1.0f);
}

struct Response {
    uint32_t status = 0;
    Bytes body;
};

struct JsonResponse {
    uint32_t status = 0;
    json::Value value;
};

Result<Response> request(const wchar_t* method, const std::string& url, const char* content_type, std::string_view body, const std::string& bearer, const Progress& progress = {});
Result<Bytes> get_bytes(const std::string& url, const Progress& progress = {});
Result<JsonResponse> get_json(const std::string& url, const std::string& bearer = {});
Result<JsonResponse> post_json(const std::string& url, const json::Value& payload);
Result<JsonResponse> post_form(const std::string& url, const std::string& form);

}