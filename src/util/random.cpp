// SPDX-License-Identifier: MIT
#include <bootforge/util.hpp>

#include <cstdio>
#include <random>

namespace bf {

void random_bytes(void* out, std::size_t size) {
    // std::random_device is backed by the OS CSPRNG on every supported
    // platform (getrandom / arc4random / BCryptGenRandom).
    static thread_local std::random_device rd;
    auto* p = static_cast<std::uint8_t*>(out);
    while (size) {
        unsigned int v = rd();
        for (std::size_t i = 0; i < sizeof v && size; ++i, --size) {
            *p++ = static_cast<std::uint8_t>(v >> (8 * i));
        }
    }
}

std::array<std::uint8_t, 16> random_guid() {
    std::array<std::uint8_t, 16> g{};
    random_bytes(g.data(), g.size());
    // On-disk layout: data3 is little-endian, so the version nibble lives in byte 7.
    g[7] = static_cast<std::uint8_t>((g[7] & 0x0F) | 0x40);
    g[8] = static_cast<std::uint8_t>((g[8] & 0x3F) | 0x80);
    return g;
}

std::string format_guid(const std::array<std::uint8_t, 16>& g) {
    char buf[40];
    std::snprintf(buf, sizeof buf,
                  "%08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X",
                  le32(g.data()), le16(g.data() + 4), le16(g.data() + 6),
                  g[8], g[9], g[10], g[11], g[12], g[13], g[14], g[15]);
    return buf;
}

} // namespace bf
