// SPDX-License-Identifier: MIT
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace bf {

inline constexpr std::uint64_t KiB = 1024ULL;
inline constexpr std::uint64_t MiB = 1024ULL * KiB;
inline constexpr std::uint64_t GiB = 1024ULL * MiB;
inline constexpr std::uint64_t TiB = 1024ULL * GiB;

/// "15.6 GiB", "512 B", ...
std::string format_size(std::uint64_t bytes);

/// "88.2 MiB/s"
std::string format_rate(double bytes_per_second);

/// "1h 02m", "3m 07s", "12s"
std::string format_duration(double seconds);

/// Parses "4096", "4K", "4KiB", "1.5G", "8MB" (binary multiples). nullopt on error.
std::optional<std::uint64_t> parse_size(std::string_view text);

/// Lower-case hex encoding.
std::string to_hex(const std::uint8_t* data, std::size_t size);

/// Fills `out` with cryptographically-seeded random bytes.
void random_bytes(void* out, std::size_t size);

/// A random RFC 4122 version-4 GUID in the on-disk (mixed-endian) layout.
std::array<std::uint8_t, 16> random_guid();

/// Formats an on-disk GUID as XXXXXXXX-XXXX-XXXX-XXXX-XXXXXXXXXXXX.
std::string format_guid(const std::array<std::uint8_t, 16>& guid);

// ---- little-endian helpers --------------------------------------------------
inline std::uint16_t le16(const std::uint8_t* p) {
    return static_cast<std::uint16_t>(p[0] | (p[1] << 8));
}
inline std::uint32_t le32(const std::uint8_t* p) {
    return std::uint32_t(p[0]) | (std::uint32_t(p[1]) << 8) |
           (std::uint32_t(p[2]) << 16) | (std::uint32_t(p[3]) << 24);
}
inline std::uint64_t le64(const std::uint8_t* p) {
    return std::uint64_t(le32(p)) | (std::uint64_t(le32(p + 4)) << 32);
}
inline void put_le16(std::uint8_t* p, std::uint16_t v) {
    p[0] = std::uint8_t(v); p[1] = std::uint8_t(v >> 8);
}
inline void put_le32(std::uint8_t* p, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) p[i] = std::uint8_t(v >> (8 * i));
}
inline void put_le64(std::uint8_t* p, std::uint64_t v) {
    for (int i = 0; i < 8; ++i) p[i] = std::uint8_t(v >> (8 * i));
}

/// Rounds `v` up to a multiple of `align` (any positive value).
constexpr std::uint64_t round_up(std::uint64_t v, std::uint64_t align) {
    return (v + align - 1) / align * align;
}

/// A heap buffer aligned for unbuffered / O_DIRECT device I/O.
class AlignedBuffer {
public:
    AlignedBuffer() = default;
    AlignedBuffer(std::size_t size, std::size_t alignment = 4096);
    AlignedBuffer(AlignedBuffer&&) noexcept = default;
    AlignedBuffer& operator=(AlignedBuffer&&) noexcept = default;

    std::uint8_t* data() noexcept { return data_.get(); }
    const std::uint8_t* data() const noexcept { return data_.get(); }
    std::size_t size() const noexcept { return size_; }
    void zero() noexcept { if (size_) std::memset(data_.get(), 0, size_); }

private:
    struct Deleter { void operator()(std::uint8_t* p) const noexcept; };
    std::unique_ptr<std::uint8_t, Deleter> data_;
    std::size_t size_ = 0;
};

} // namespace bf
