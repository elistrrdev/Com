#include "launcher/servers.h"

#include "launcher/json.h"
#include "shared/text.h"

namespace servers {

namespace {

constexpr uint32_t MAX_STATUS_BYTES = 2 * 1024 * 1024;
constexpr std::string_view ICON_PREFIX = "data:image/png;base64,";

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
        bool ok = false;
        for (const ADDRINFOW* at = info; at && !ok; at = at->ai_next) {
            if (sock_ != INVALID_SOCKET) {
                closesocket(sock_);
            }
            sock_ = socket(at->ai_family, SOCK_STREAM, IPPROTO_TCP);
            ok = sock_ != INVALID_SOCKET && connect_with_timeout(at->ai_addr, static_cast<int>(at->ai_addrlen));
        }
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

std::optional<HostPort> lookup_srv(const std::string& host) {
    DNS_RECORDW* records = nullptr;
    std::wstring name = L"_minecraft._tcp." + wide(host);
    if (DnsQuery_W(name.c_str(), DNS_TYPE_SRV, DNS_QUERY_STANDARD, nullptr, &records, nullptr) != 0) {
        return std::nullopt;
    }
    const DNS_SRV_DATAW* best = nullptr;
    for (const DNS_RECORDW* r = records; r; r = r->pNext) {
        if (r->wType == DNS_TYPE_SRV && (!best || r->Data.Srv.wPriority < best->wPriority)) {
            best = &r->Data.Srv;
        }
    }
    std::optional<HostPort> out;
    if (best && best->pNameTarget && best->pNameTarget[0] != L'\0') {
        out = HostPort{narrow(best->pNameTarget), best->wPort};
    }
    DnsRecordListFree(records, DnsFreeRecordList);
    return out;
}

events::ServerPing ping_server(const std::string& addr, const std::string& version_id) {
    const events::ServerPing offline{addr, false, std::nullopt, {}};
    HostPort target = resolve(addr);
    Socket stream;
    if (!stream.connect(target)) {
        return offline;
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
        return offline;
    }

    auto len = stream.read_varint();
    auto id = len ? stream.read_varint() : std::nullopt;
    if (!id || *id != 0) {
        return offline;
    }
    auto json_len = stream.read_varint();
    if (!json_len || *json_len == 0 || *json_len > MAX_STATUS_BYTES) {
        return offline;
    }
    std::string buf(*json_len, '\0');
    if (!stream.read_exact(buf.data(), buf.size())) {
        return offline;
    }
    auto val = json::parse(buf);
    if (!val || !val->is_object()) {
        return offline;
    }
    auto online = (*val)["players"]["online"].as_u64();
    std::string icon = (*val)["favicon"].str();
    icon = icon.starts_with(ICON_PREFIX) ? text::replace_all(icon.substr(ICON_PREFIX.size()), "\n", "") : std::string();
    return {addr, true, online ? std::optional(static_cast<uint32_t>(*online)) : std::nullopt, icon};
}

}

HostPort resolve(std::string_view addr) {
    HostPort target = split_host_port(addr);
    if (target.host.size() != text::trim(addr).size()) {
        return target;
    }
    return lookup_srv(target.host).value_or(target);
}

void spawn_pings(const std::vector<ServerEntry>& list, const std::string& version_id, const EventChannel& tx) {
    for (const ServerEntry& server : list) {
        if (server.ping != PingState::Checking) {
            continue;
        }
        std::thread([addr = server.address, version_id, tx] { tx.send(ping_server(addr, version_id)); }).detach();
    }
}

}