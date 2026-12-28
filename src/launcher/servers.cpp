#include "launcher/servers.h"

#include "launcher/json.h"
#include "shared/files.h"
#include "shared/paths.h"

namespace servers {

namespace {

constexpr uint32_t MAX_STATUS_BYTES = 2 * 1024 * 1024;

class Socket {
public:
    Socket() = default;
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
    ~Socket() {
        if (sock_ != INVALID_SOCKET) {
            closesocket(sock_);
        }
    }

    bool connect(const HostPort& target) {
        ADDRINFOW hints{};
        hints.ai_socktype = SOCK_STREAM;
        ADDRINFOW* info = nullptr;
        if (GetAddrInfoW(wide(target.host).c_str(), std::to_wstring(target.port).c_str(), &hints, &info) != 0 || !info) {
            return false;
        }
        sock_ = socket(info->ai_family, SOCK_STREAM, IPPROTO_TCP);
        bool ok = sock_ != INVALID_SOCKET && connect_with_timeout(info->ai_addr, static_cast<int>(info->ai_addrlen));
        FreeAddrInfoW(info);
        return ok;
    }

    bool write_all(const Bytes& data) {
        size_t done = 0;
        while (done < data.size()) {
            int n = send(sock_, reinterpret_cast<const char*>(data.data()) + done, static_cast<int>(data.size() - done), 0);
            if (n <= 0) {
                return false;
            }
            done += static_cast<size_t>(n);
        }
        return true;
    }

    bool read_exact(void* out, size_t len) {
        char* p = static_cast<char*>(out);
        while (len > 0) {
            int n = recv(sock_, p, static_cast<int>(len), 0);
            if (n <= 0) {
                return false;
            }
            p += n;
            len -= static_cast<size_t>(n);
        }
        return true;
    }

    std::optional<uint32_t> read_varint() {
        uint32_t num = 0;
        for (uint32_t shift = 0; shift < 35; shift += 7) {
            uint8_t b;
            if (!read_exact(&b, 1)) {
                return std::nullopt;
            }
            num |= static_cast<uint32_t>(b & 0x7f) << shift;
            if (!(b & 0x80)) {
                return num;
            }
        }
        return std::nullopt;
    }

private:
    bool connect_with_timeout(const sockaddr* addr, int len) {
        u_long nonblocking = 1;
        ioctlsocket(sock_, FIONBIO, &nonblocking);
        if (::connect(sock_, addr, len) != 0) {
            if (WSAGetLastError() != WSAEWOULDBLOCK) {
                return false;
            }
            fd_set writable;
            fd_set failed;
            FD_ZERO(&writable);
            FD_ZERO(&failed);
            FD_SET(sock_, &writable);
            FD_SET(sock_, &failed);
            timeval timeout{3, 0};
            if (select(0, nullptr, &writable, &failed, &timeout) <= 0 || !FD_ISSET(sock_, &writable)) {
                return false;
            }
        }
        nonblocking = 0;
        ioctlsocket(sock_, FIONBIO, &nonblocking);
        DWORD ms = 3000;
        setsockopt(sock_, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&ms), sizeof(ms));
        setsockopt(sock_, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&ms), sizeof(ms));
        return true;
    }

    SOCKET sock_ = INVALID_SOCKET;
};

void put_varint(Bytes& out, uint32_t v) {
    do {
        uint8_t b = v & 0x7f;
        v >>= 7;
        out.push_back(v ? b | 0x80 : b);
    } while (v);
}

void put_u16(Bytes& out, size_t v) {
    out.push_back(static_cast<uint8_t>(v >> 8));
    out.push_back(static_cast<uint8_t>(v));
}

void put_text(Bytes& out, std::string_view s) {
    out.insert(out.end(), s.begin(), s.end());
}

void put_nbt_str(Bytes& out, std::string_view s) {
    put_u16(out, s.size());
    put_text(out, s);
}

void put_nbt_tag_str(Bytes& out, std::string_view name, std::string_view val) {
    out.push_back(8);
    put_nbt_str(out, name);
    put_nbt_str(out, val);
}

std::optional<uint32_t> ping_server(const std::string& addr, const std::string& version_id) {
    HostPort target = split_host_port(addr);
    Socket stream;
    if (!stream.connect(target)) {
        return std::nullopt;
    }
    Bytes hs;
    put_varint(hs, 0);
    put_varint(hs, version_id == "1.7.10" ? 5u : 47u);
    put_varint(hs, static_cast<uint32_t>(target.host.size()));
    put_text(hs, target.host);
    put_u16(hs, target.port);
    put_varint(hs, 1);

    Bytes pkt;
    put_varint(pkt, static_cast<uint32_t>(hs.size()));
    pkt.insert(pkt.end(), hs.begin(), hs.end());
    pkt.push_back(1);
    pkt.push_back(0);
    if (!stream.write_all(pkt)) {
        return std::nullopt;
    }

    auto len = stream.read_varint();
    auto id = len ? stream.read_varint() : std::nullopt;
    if (!id || *id != 0) {
        return std::nullopt;
    }
    auto json_len = stream.read_varint();
    if (!json_len || *json_len == 0 || *json_len > MAX_STATUS_BYTES) {
        return std::nullopt;
    }
    std::string buf(*json_len, '\0');
    if (!stream.read_exact(buf.data(), buf.size())) {
        return std::nullopt;
    }
    auto val = json::parse(buf);
    if (!val || !(*val)["players"].find("max")) {
        return std::nullopt;
    }
    auto online = (*val)["players"]["online"].as_u64();
    return online ? std::optional(static_cast<uint32_t>(*online)) : std::nullopt;
}

}

HostPort split_host_port(std::string_view addr) {
    std::string_view trimmed = text::trim(addr);
    size_t colon = trimmed.rfind(':');
    if (colon != std::string_view::npos) {
        auto port = text::parse_u32(trimmed.substr(colon + 1));
        if (port && *port <= 65535) {
            return {std::string(trimmed.substr(0, colon)), static_cast<uint16_t>(*port)};
        }
    }
    return {std::string(trimmed), 25565};
}

void spawn_ping_all(const std::vector<ServerEntry>& list, const std::string& version_id, const EventChannel& tx) {
    for (size_t i = 0; i < list.size(); ++i) {
        std::thread([i, addr = list[i].address, version_id, tx] {
            tx.send(events::ServerPing{i, ping_server(addr, version_id)});
        }).detach();
    }
}

DWORD write_servers_dat(const std::vector<ServerEntry>& list) {
    Bytes out;
    out.push_back(10);
    put_nbt_str(out, "");
    out.push_back(9);
    put_nbt_str(out, "servers");
    out.push_back(10);
    put_u16(out, list.size() >> 16);
    put_u16(out, list.size());
    for (const ServerEntry& s : list) {
        put_nbt_tag_str(out, "ip", s.address);
        put_nbt_tag_str(out, "name", s.name);
        out.push_back(0);
    }
    out.push_back(0);
    std::string dir = paths::game_dir();
    if (DWORD err = files::create_dirs(dir)) {
        return err;
    }
    return files::write(files::join(dir, "servers.dat"), out);
}

}