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

struct Contents {
    Bytes other_tags;
    Bytes entries;
    uint32_t count = 0;
    std::vector<std::string> addresses;
};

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
    size_t start = in.pos();
    for (uint32_t i = 0; in.ok() && i < count; ++i) {
        while (in.ok()) {
            uint8_t type = static_cast<uint8_t>(in.number(1));
            if (type == END) {
                break;
            }
            std::string name = in.string();
            if (name == "ip" && type == STRING) {
                out.addresses.push_back(normalized(in.string()));
            } else {
                in.skip(type);
            }
        }
    }
    if (!in.ok()) {
        return false;
    }
    append(out.entries, data, start, in.pos());
    out.count = count;
    return true;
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
    put_number(out, contents.count, 4);
    out.insert(out.end(), contents.entries.begin(), contents.entries.end());
    out.push_back(END);
    return out;
}

}

Result<size_t> add_missing(const std::vector<ServerEntry>& list, const std::string& game_dir) {
    using R = Result<size_t>;
    std::string path = files::join(game_dir, "servers.dat");
    Contents contents;
    if (files::exists(path)) {
        auto data = files::read(path);
        if (!data) {
            return R::fail("The in-game server list could not be read.");
        }
        if (!data->empty() && !read_contents(*data, contents)) {
            return R::fail("The in-game server list is damaged and was left untouched.");
        }
    }
    size_t added = 0;
    for (const ServerEntry& server : list) {
        std::string address = normalized(server.address);
        if (std::find(contents.addresses.begin(), contents.addresses.end(), address) != contents.addresses.end()) {
            continue;
        }
        put_string_tag(contents.entries, "ip", server.address);
        put_string_tag(contents.entries, "name", server.name);
        contents.entries.push_back(END);
        contents.addresses.push_back(std::move(address));
        ++contents.count;
        ++added;
    }
    if (added == 0) {
        return added;
    }
    if (DWORD err = files::create_dirs(game_dir)) {
        return R::fail(files::os_error(err));
    }
    if (!files::write_atomic(path, build(contents))) {
        return R::fail("The in-game server list could not be saved.");
    }
    return added;
}

}