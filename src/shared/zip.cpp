#include "shared/zip.h"

#include "shared/files.h"
#include "shared/inflate.h"

namespace zip {

namespace {

constexpr uint32_t SIG_END = 0x06054b50;
constexpr uint32_t SIG_CENTRAL = 0x02014b50;
constexpr uint32_t SIG_LOCAL = 0x04034b50;

bool has(const Bytes& b, size_t off, size_t len) {
    return off <= b.size() && len <= b.size() - off;
}

uint32_t u16(const Bytes& b, size_t off) {
    return has(b, off, 2) ? b[off] | (b[off + 1] << 8) : 0u;
}

uint32_t u32(const Bytes& b, size_t off) {
    return u16(b, off) | (u16(b, off + 2) << 16);
}

std::optional<size_t> find_end(const Bytes& data) {
    if (data.size() < 22) {
        return std::nullopt;
    }
    size_t stop = data.size() > 65557 ? data.size() - 65557 : 0;
    for (size_t i = data.size() - 22;; --i) {
        if (u32(data, i) == SIG_END) {
            return i;
        }
        if (i <= stop) {
            return std::nullopt;
        }
    }
}

std::optional<std::string> safe_rel_path(const std::string& name) {
    std::string clean = text::replace_all(name, "\\", "/");
    if (clean.starts_with('/') || clean.find(':') != std::string::npos) {
        return std::nullopt;
    }
    std::string out;
    size_t start = 0;
    while (start <= clean.size()) {
        size_t end = std::min(clean.find('/', start), clean.size());
        std::string part = clean.substr(start, end - start);
        start = end + 1;
        if (part.empty() || part == ".") {
            continue;
        }
        if (part == "..") {
            return std::nullopt;
        }
        out = out.empty() ? part : files::join(out, part);
    }
    if (out.empty()) {
        return std::nullopt;
    }
    return out;
}

}

Result<size_t> extract(const Bytes& data, const std::string& dest, const Filter& filter) {
    using R = Result<size_t>;
    auto end = find_end(data);
    if (!end) {
        return R::fail("missing zip eocd");
    }
    size_t total = u16(data, *end + 10);
    size_t pos = u32(data, *end + 16);
    if (DWORD err = files::create_dirs(dest)) {
        return R::fail(files::os_error(err));
    }

    size_t extracted = 0;
    for (size_t n = 0; n < total && u32(data, pos) == SIG_CENTRAL && has(data, pos, 46); ++n) {
        uint32_t method = u16(data, pos + 10);
        size_t comp_size = u32(data, pos + 20);
        size_t name_len = u16(data, pos + 28);
        size_t extra_len = u16(data, pos + 30);
        size_t comment_len = u16(data, pos + 32);
        size_t local = u32(data, pos + 42);
        std::string name;
        if (has(data, pos + 46, name_len)) {
            name.assign(reinterpret_cast<const char*>(data.data()) + pos + 46, name_len);
        }
        pos += 46 + name_len + extra_len + comment_len;

        if (name.empty() || name.ends_with('/')) {
            continue;
        }
        auto rel = filter(name);
        auto safe = rel ? safe_rel_path(*rel) : std::nullopt;
        if (!safe || u32(data, local) != SIG_LOCAL) {
            continue;
        }
        size_t start = local + 30 + u16(data, local + 26) + u16(data, local + 28);
        if (!has(data, start, comp_size)) {
            continue;
        }
        std::span<const uint8_t> packed(data.data() + start, comp_size);
        Bytes bytes;
        if (method == 0) {
            bytes.assign(packed.begin(), packed.end());
        } else if (method == 8) {
            if (!inflate_raw(packed, bytes)) {
                return R::fail("deflate failed");
            }
        } else {
            continue;
        }
        std::string out_path = files::join(dest, *safe);
        if (auto parent = files::parent(out_path)) {
            if (DWORD err = files::create_dirs(*parent)) {
                return R::fail(files::os_error(err));
            }
        }
        if (DWORD err = files::write(out_path, bytes)) {
            return R::fail(files::os_error(err));
        }
        ++extracted;
    }
    return extracted;
}

Result<size_t> extract_strip_top(const Bytes& data, const std::string& dest) {
    return extract(data, dest, [](const std::string& name) -> std::optional<std::string> {
        std::string norm = text::replace_all(name, "\\", "/");
        size_t slash = norm.find('/');
        if (slash == std::string::npos || slash + 1 == norm.size()) {
            return std::nullopt;
        }
        return norm.substr(slash + 1);
    });
}

}