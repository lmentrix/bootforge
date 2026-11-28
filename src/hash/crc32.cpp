// SPDX-License-Identifier: MIT
#include <bootforge/hash.hpp>

namespace bf {
namespace {

// Slicing-by-4 tables for the reflected IEEE polynomial 0xEDB88320.
struct Tables {
    std::uint32_t t[4][256];
    Tables() {
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[0][i] = c;
        }
        for (std::uint32_t i = 0; i < 256; ++i)
            for (int s = 1; s < 4; ++s)
                t[s][i] = (t[s - 1][i] >> 8) ^ t[0][t[s - 1][i] & 0xFF];
    }
};
const Tables& tables() {
    static const Tables t;
    return t;
}

} // namespace

std::uint32_t crc32(const void* data, std::size_t size, std::uint32_t crc) {
    const auto& T = tables().t;
    const auto* p = static_cast<const std::uint8_t*>(data);
    crc = ~crc;
    while (size >= 4) {
        crc ^= std::uint32_t(p[0]) | (std::uint32_t(p[1]) << 8) |
               (std::uint32_t(p[2]) << 16) | (std::uint32_t(p[3]) << 24);
        crc = T[3][crc & 0xFF] ^ T[2][(crc >> 8) & 0xFF] ^ T[1][(crc >> 16) & 0xFF] ^ T[0][crc >> 24];
        p += 4;
        size -= 4;
    }
    while (size--) crc = T[0][(crc ^ *p++) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

std::vector<std::uint8_t> Crc32::finish() {
    return {std::uint8_t(crc_ >> 24), std::uint8_t(crc_ >> 16), std::uint8_t(crc_ >> 8), std::uint8_t(crc_)};
}

} // namespace bf
