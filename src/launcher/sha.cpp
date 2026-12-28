#include "launcher/sha.h"

namespace {

template <size_t N>
std::string hash_hex(BCRYPT_ALG_HANDLE algorithm, const Bytes& data) {
    constexpr char HEX[] = "0123456789abcdef";
    uint8_t digest[N] = {};
    if (BCryptHash(algorithm, nullptr, 0, const_cast<PUCHAR>(data.data()), static_cast<ULONG>(data.size()), digest, sizeof(digest)) < 0) {
        return {};
    }
    std::string out;
    for (uint8_t b : digest) {
        out.push_back(HEX[b >> 4]);
        out.push_back(HEX[b & 15]);
    }
    return out;
}

}

std::string sha1_hex(const Bytes& data) {
    return hash_hex<20>(BCRYPT_SHA1_ALG_HANDLE, data);
}

std::string sha256_hex(const Bytes& data) {
    return hash_hex<32>(BCRYPT_SHA256_ALG_HANDLE, data);
}