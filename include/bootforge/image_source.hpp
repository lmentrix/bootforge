// SPDX-License-Identifier: MIT
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace bf {

enum class Compression { None, Gzip, Xz, Zstd, Bzip2, Zip };
const char* to_string(Compression c);

/// Sniffs the compression format from magic bytes.
Compression detect_compression(const std::uint8_t* header, std::size_t size);
Compression detect_compression(const std::string& path);
/// Whether this build can decompress `c` on the fly.
bool compression_supported(Compression c);

/// A sequential stream of (decompressed) image bytes.
class ImageSource {
public:
    virtual ~ImageSource() = default;
    /// Reads up to `size` bytes; returns 0 at end of stream.
    virtual std::size_t read(void* buffer, std::size_t size) = 0;
    /// Decompressed size if known up-front (always known for raw images).
    virtual std::optional<std::uint64_t> size() const = 0;
    /// Bytes consumed from the underlying file — drives progress for compressed images.
    virtual std::uint64_t input_position() const = 0;
    /// Size of the underlying file.
    virtual std::uint64_t input_size() const = 0;
    virtual Compression compression() const = 0;

    /// Opens `path`, transparently decompressing gz / xz / zst images.
    static std::unique_ptr<ImageSource> open(const std::string& path);
};

} // namespace bf
