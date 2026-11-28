// SPDX-License-Identifier: MIT
// SHA-1 (FIPS 180-4). Provided for checking legacy published checksums only.
#include <bootforge/hash.hpp>

#include <algorithm>
#include <cstring>

namespace bf {
namespace {
constexpr std::uint32_t rotl(std::uint32_t x, int c) { return (x << c) | (x >> (32 - c)); }
std::uint32_t be32(const std::uint8_t* p) {
    return (std::uint32_t(p[0]) << 24) | (std::uint32_t(p[1]) << 16) | (std::uint32_t(p[2]) << 8) | p[3];
}
} // namespace

Sha1::Sha1() : s_{0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0} {}

void Sha1::block(const std::uint8_t* p) {
    std::uint32_t w[80];
    for (int i = 0; i < 16; ++i) w[i] = be32(p + 4 * i);
    for (int i = 16; i < 80; ++i) w[i] = rotl(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    std::uint32_t a = s_[0], b = s_[1], c = s_[2], d = s_[3], e = s_[4];
    for (int i = 0; i < 80; ++i) {
        std::uint32_t f, k;
        if (i < 20)      { f = (b & c) | (~b & d);           k = 0x5A827999; }
        else if (i < 40) { f = b ^ c ^ d;                    k = 0x6ED9EBA1; }
        else if (i < 60) { f = (b & c) | (b & d) | (c & d);  k = 0x8F1BBCDC; }
        else             { f = b ^ c ^ d;                    k = 0xCA62C1D6; }
        std::uint32_t t = rotl(a, 5) + f + e + k + w[i];
        e = d; d = c; c = rotl(b, 30); b = a; a = t;
    }
    s_[0] += a; s_[1] += b; s_[2] += c; s_[3] += d; s_[4] += e;
}

void Sha1::update(const void* data, std::size_t size) {
    const auto* p = static_cast<const std::uint8_t*>(data);
    std::size_t have = static_cast<std::size_t>(len_ % 64);
    len_ += size;
    if (have) {
        std::size_t take = std::min<std::size_t>(64 - have, size);
        std::memcpy(buf_.data() + have, p, take);
        p += take; size -= take; have += take;
        if (have < 64) return;
        block(buf_.data());
    }
    for (; size >= 64; p += 64, size -= 64) block(p);
    if (size) std::memcpy(buf_.data(), p, size);
}

std::vector<std::uint8_t> Sha1::finish() {
    std::uint64_t bits = len_ * 8;
    std::uint8_t pad[72] = {0x80};
    std::size_t padlen = (len_ % 64 < 56) ? 56 - len_ % 64 : 120 - len_ % 64;
    update(pad, padlen);
    std::uint8_t lenb[8];
    for (int i = 0; i < 8; ++i) lenb[i] = std::uint8_t(bits >> (56 - 8 * i));
    update(lenb, 8);
    std::vector<std::uint8_t> out(20);
    for (int i = 0; i < 5; ++i)
        for (int j = 0; j < 4; ++j) out[4 * i + j] = std::uint8_t(s_[i] >> (24 - 8 * j));
    return out;
}

} // namespace bf
