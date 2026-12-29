#include "launcher/servers_dat.h"

#include "shared/files.h"

namespace servers_dat {

namespace {

enum Tag : uint8_t {
    END = 0,
    BYTE_ARRAY = 7,
    STRING = 8,
    LIST = 9,
    COMPOUND = 10,
    INT_ARRAY = 11,
};

constexpr int MAX_DEPTH = 64;
constexpr size_t MAX_ICON_BYTES = 256 * 1024;
constexpr uint8_t ICON_SIZE = 64;

class Reader {
public:
    explicit Reader(const Bytes& data) : data_(data) {}

    bool ok() const { return ok_; }
    size_t pos() const { return pos_; }

    uint32_t number(size_t bytes) {
        size_t at = pos_;
        if (!advance(bytes)) {
            return 0;
        }
        uint32_t v = 0;
        for (size_t i = 0; i < bytes; ++i) {
            v = (v << 8) | data_[at + i];
        }
        return v;
    }

    std::string string() {
        size_t len = number(2);
        size_t at = pos_;
        if (!advance(len)) {
            return {};
        }
        return std::string(reinterpret_cast<const char*>(data_.data()) + at, len);
    }

    bool skip(uint8_t type, int depth = 0) {
        constexpr size_t SIZES[] = {0, 1, 2, 4, 8, 4, 8};
        if (depth > MAX_DEPTH) {
            return ok_ = false;
        }
        if (type > END && type < BYTE_ARRAY) {
            return advance(SIZES[type]);
        }
        switch (type) {
        case BYTE_ARRAY:
            return advance(number(4));
        case INT_ARRAY:
            return advance(static_cast<size_t>(number(4)) * 4);
        case STRING:
            return advance(number(2));
        case LIST: {
            uint8_t item = static_cast<uint8_t>(number(1));
            uint32_t count = number(4);
            if (item == END) {
                return ok_ = ok_ && count == 0;
            }
            for (uint32_t i = 0; ok_ && i < count; ++i) {
                skip(item, depth + 1);
            }
            return ok_;
        }
        case COMPOUND:
            while (ok_) {
                uint8_t child = static_cast<uint8_t>(number(1));
                if (child == END) {
                    break;
                }
                string();
                skip(child, depth + 1);
            }
            return ok_;
        default:
            return ok_ = false;
        }
    }

private:
    bool advance(size_t count) {
        if (!ok_ || count > data_.size() - pos_) {
            return ok_ = false;
        }
        pos_ += count;
        return true;
    }

    const Bytes& data_;
    size_t pos_ = 0;
    bool ok_ = true;
};

struct Entry {
    std::string name;
    std::string ip;
    std::string icon;
    Bytes other_tags;
};

struct Contents {
    Bytes other_tags;
    std::vector<Entry> entries;
};

std::string to_java(std::string_view s) {
    std::string out;
    for (wchar_t c : wide(s)) {
        uint32_t u = c;
        if (u != 0 && u < 0x80) {
            out.push_back(static_cast<char>(u));
        } else if (u < 0x800) {
            out.push_back(static_cast<char>(0xc0 | (u >> 6)));
            out.push_back(static_cast<char>(0x80 | (u & 0x3f)));
        } else {
            out.push_back(static_cast<char>(0xe0 | (u >> 12)));
            out.push_back(static_cast<char>(0x80 | ((u >> 6) & 0x3f)));
            out.push_back(static_cast<char>(0x80 | (u & 0x3f)));
        }
    }
    return out;
}

std::string from_java(std::string_view s) {
    std::wstring out;
    for (size_t i = 0; i < s.size();) {
        uint32_t c = static_cast<uint8_t>(s[i]);
        size_t len = c < 0x80 ? 1 : c < 0xe0 ? 2 : 3;
        if (i + len > s.size()) {
            break;
        }
        uint32_t v = len == 1 ? c : len == 2 ? c & 0x1f : c & 0x0f;
        for (size_t k = 1; k < len; ++k) {
            v = (v << 6) | (static_cast<uint8_t>(s[i + k]) & 0x3f);
        }
        out.push_back(static_cast<wchar_t>(v));
        i += len;
    }
    return narrow(out);
}

std::string normalized(std::string_view address) {
    std::string out = text::lower(text::trim(address));
    if (out.ends_with(":25565")) {
        out.resize(out.size() - 6);
    }
    return out;
}

void append(Bytes& out, const Bytes& data, size_t from, size_t to) {
    out.insert(out.end(), data.begin() + static_cast<ptrdiff_t>(from), data.begin() + static_cast<ptrdiff_t>(to));
}

bool read_entries(Reader& in, const Bytes& data, Contents& out) {
    uint8_t item = static_cast<uint8_t>(in.number(1));
    uint32_t count = in.number(4);
    if (!in.ok() || (item != COMPOUND && count != 0)) {
        return false;
    }
    for (uint32_t i = 0; in.ok() && i < count; ++i) {
        Entry entry;
        while (in.ok()) {
            size_t start = in.pos();
            uint8_t type = static_cast<uint8_t>(in.number(1));
            if (type == END) {
                break;
            }
            std::string tag = in.string();
            if (type == STRING && tag == "ip") {
                entry.ip = in.string();
            } else if (type == STRING && tag == "name") {
                entry.name = in.string();
            } else if (type == STRING && tag == "icon") {
                entry.icon = in.string();
            } else if (in.skip(type)) {
                append(entry.other_tags, data, start, in.pos());
            }
        }
        out.entries.push_back(std::move(entry));
    }
    return in.ok();
}

bool read_contents(const Bytes& data, Contents& out) {
    Reader in(data);
    if (in.number(1) != COMPOUND) {
        return false;
    }
    in.string();
    while (in.ok()) {
        size_t start = in.pos();
        uint8_t type = static_cast<uint8_t>(in.number(1));
        if (type == END) {
            return in.ok();
        }
        std::string name = in.string();
        if (name == "servers" && type == LIST) {
            if (!read_entries(in, data, out)) {
                return false;
            }
        } else if (in.skip(type)) {
            append(out.other_tags, data, start, in.pos());
        }
    }
    return false;
}

void put_number(Bytes& out, uint32_t v, int bytes) {
    for (int shift = (bytes - 1) * 8; shift >= 0; shift -= 8) {
        out.push_back(static_cast<uint8_t>(v >> shift));
    }
}

void put_string(Bytes& out, std::string_view s) {
    put_number(out, static_cast<uint32_t>(s.size()), 2);
    out.insert(out.end(), s.begin(), s.end());
}

void put_string_tag(Bytes& out, std::string_view name, std::string_view value) {
    out.push_back(STRING);
    put_string(out, name);
    put_string(out, value);
}

Bytes build(const Contents& contents) {
    Bytes out;
    out.push_back(COMPOUND);
    put_string(out, "");
    out.insert(out.end(), contents.other_tags.begin(), contents.other_tags.end());
    out.push_back(LIST);
    put_string(out, "servers");
    out.push_back(COMPOUND);
    put_number(out, static_cast<uint32_t>(contents.entries.size()), 4);
    for (const Entry& entry : contents.entries) {
        put_string_tag(out, "name", entry.name);
        put_string_tag(out, "ip", entry.ip);
        if (!entry.icon.empty()) {
            put_string_tag(out, "icon", entry.icon);
        }
        out.insert(out.end(), entry.other_tags.begin(), entry.other_tags.end());
        out.push_back(END);
    }
    out.push_back(END);
    return out;
}

Result<Contents> read_file(const std::string& game_dir) {
    using R = Result<Contents>;
    std::string file = path(game_dir);
    Contents contents;
    if (files::exists(file)) {
        auto data = files::read(file);
        if (!data) {
            return R::fail("The server list could not be read.");
        }
        if (!data->empty() && !read_contents(*data, contents)) {
            return R::fail("The server list is damaged and was left untouched.");
        }
    }
    return contents;
}

Result<bool> write_file(const std::string& game_dir, const Contents& contents) {
    using R = Result<bool>;
    if (DWORD err = files::create_dirs(game_dir)) {
        return R::fail(files::os_error(err));
    }
    if (!files::write_atomic(path(game_dir), build(contents))) {
        return R::fail("The server list could not be saved.");
    }
    return true;
}

bool matches(const Entry& entry, const ServerEntry& server) {
    return from_java(entry.ip) == server.address && from_java(entry.name) == server.name;
}

template <class Change>
Result<bool> change_entry(const std::string& game_dir, size_t index, const ServerEntry& before, Change change) {
    using R = Result<bool>;
    auto contents = read_file(game_dir);
    if (!contents) {
        return R::fail(contents.error);
    }
    auto& entries = contents->entries;
    auto same = [&](const Entry& entry) { return matches(entry, before); };
    auto at = index < entries.size() && same(entries[index]) ? entries.begin() + static_cast<ptrdiff_t>(index) : std::find_if(entries.begin(), entries.end(), same);
    if (at == entries.end()) {
        return R::fail("Minecraft changed this server in the meantime.");
    }
    change(entries, at);
    return write_file(game_dir, *contents);
}

}

std::string path(const std::string& game_dir) {
    return files::join(game_dir, "servers.dat");
}

Result<std::vector<ServerEntry>> load(const std::string& game_dir) {
    using R = Result<std::vector<ServerEntry>>;
    auto contents = read_file(game_dir);
    if (!contents) {
        return R::fail(contents.error);
    }
    std::vector<ServerEntry> out;
    for (const Entry& entry : contents->entries) {
        ServerEntry server;
        server.name = from_java(entry.name);
        server.address = from_java(entry.ip);
        server.icon = entry.icon;
        out.push_back(std::move(server));
    }
    return out;
}

Result<bool> add_missing(const std::string& game_dir, const std::vector<ServerEntry>& list) {
    auto contents = read_file(game_dir);
    if (!contents) {
        return Result<bool>::fail(contents.error);
    }
    for (const ServerEntry& server : list) {
        std::string address = normalized(server.address);
        bool known = std::any_of(contents->entries.begin(), contents->entries.end(), [&](const Entry& entry) { return normalized(from_java(entry.ip)) == address; });
        if (!known) {
            contents->entries.push_back({to_java(server.name), to_java(server.address), {}, {}});
        }
    }
    return write_file(game_dir, *contents);
}

Result<bool> edit(const std::string& game_dir, size_t index, const ServerEntry& before, const ServerEntry& after) {
    return change_entry(game_dir, index, before, [&](std::vector<Entry>&, std::vector<Entry>::iterator at) {
        at->name = to_java(after.name);
        if (normalized(before.address) != normalized(after.address)) {
            at->icon.clear();
        }
        at->ip = to_java(after.address);
    });
}

Result<bool> remove(const std::string& game_dir, size_t index, const ServerEntry& before) {
    return change_entry(game_dir, index, before, [](std::vector<Entry>& entries, std::vector<Entry>::iterator at) { entries.erase(at); });
}

std::optional<Bytes> decode_icon(const std::string& base64) {
    DWORD size = 0;
    DWORD length = static_cast<DWORD>(base64.size());
    if (base64.empty() || !CryptStringToBinaryA(base64.c_str(), length, CRYPT_STRING_BASE64, nullptr, &size, nullptr, nullptr) || size > MAX_ICON_BYTES) {
        return std::nullopt;
    }
    Bytes png(size);
    if (!CryptStringToBinaryA(base64.c_str(), length, CRYPT_STRING_BASE64, png.data(), &size, nullptr, nullptr)) {
        return std::nullopt;
    }
    constexpr uint8_t DIMENSIONS[] = {0, 0, 0, ICON_SIZE, 0, 0, 0, ICON_SIZE};
    if (png.size() < 24 || !std::equal(std::begin(DIMENSIONS), std::end(DIMENSIONS), png.begin() + 16)) {
        return std::nullopt;
    }
    return png;
}

}