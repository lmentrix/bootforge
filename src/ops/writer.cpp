// SPDX-License-Identifier: MIT
#include <bootforge/block_device.hpp>
#include <bootforge/error.hpp>
#include <bootforge/hash.hpp>
#include <bootforge/image_source.hpp>
#include <bootforge/operations.hpp>
#include <bootforge/util.hpp>

#include <algorithm>
#include <chrono>

namespace bf {
namespace {

using Clock = std::chrono::steady_clock;

double seconds_since(Clock::time_point t0) {
    return std::chrono::duration<double>(Clock::now() - t0).count();
}

void check_cancel(const std::atomic<bool>* c) {
    if (c && c->load(std::memory_order_relaxed)) throw Cancelled();
}

/// Reads until `size` bytes are available or the stream ends.
std::size_t fill(ImageSource& src, std::uint8_t* buf, std::size_t size) {
    std::size_t n = 0;
    while (n < size) {
        std::size_t r = src.read(buf + n, size - n);
        if (r == 0) break;
        n += r;
    }
    return n;
}

double fraction_of(const ImageSource& src, std::uint64_t done) {
    if (auto s = src.size(); s && *s) return std::min(1.0, double(done) / double(*s));
    if (src.input_size()) return std::min(1.0, double(src.input_position()) / double(src.input_size()));
    return 0.0;
}

} // namespace

WriteResult write_image(const std::string& image_path, BlockDevice& dev, const WriteOptions& opt,
                        const ProgressCallback& progress) {
    WriteResult result;
    auto src = ImageSource::open(image_path);
    const std::uint32_t ss = dev.sector_size();
    const auto known = src->size();

    if (dev.is_device() && known && *known > dev.size())
        throw Error("the image (" + format_size(*known) + ") is larger than " + dev.path() + " (" +
                    format_size(dev.size()) + ")");
    if (known && *known == 0) throw Error(image_path + " is empty");

    const std::size_t block = static_cast<std::size_t>(
        round_up(std::max<std::size_t>(opt.block_size, 64 * 1024), std::max<std::uint32_t>(ss, 4096)));
    AlignedBuffer buf(block);
    std::unique_ptr<Hasher> hasher;
    if (!opt.hash_algorithm.empty()) hasher = make_hasher(opt.hash_algorithm);

    // ---- write pass -------------------------------------------------------------
    auto t0 = Clock::now();
    std::uint64_t offset = 0;
    for (;;) {
        check_cancel(opt.cancel);
        std::size_t n = fill(*src, buf.data(), block);
        if (n == 0) break;
        if (hasher) hasher->update(buf.data(), n);

        std::size_t out = n;
        if (dev.is_device() && n % ss) {
            // Devices only accept whole sectors: zero-pad the final partial one.
            out = static_cast<std::size_t>(round_up(n, ss));
            std::memset(buf.data() + n, 0, out - n);
        }
        if (dev.is_device() && offset + out > dev.size())
            throw Error("the decompressed image does not fit on " + dev.path() + " (" + format_size(dev.size()) + ")");
        dev.write_at(offset, buf.data(), out);
        offset += n;
        if (progress) progress({"write", offset, known.value_or(0), fraction_of(*src, offset)});
    }
    if (progress) progress({"write", offset, offset, 1.0});
    if (progress) progress({"sync", offset, offset, 1.0});
    dev.sync();
    result.bytes_written = offset;
    result.write_seconds = seconds_since(t0);
    if (hasher) result.digest = hasher->finish_hex();

    // ---- verify pass ------------------------------------------------------------
    if (opt.verify) {
        auto t1 = Clock::now();
        dev.drop_caches();
        auto again = ImageSource::open(image_path);
        AlignedBuffer disk(block);
        std::uint64_t pos = 0;
        while (pos < result.bytes_written) {
            check_cancel(opt.cancel);
            std::size_t n = fill(*again, buf.data(), block);
            if (n == 0) break;
            dev.read_at(pos, disk.data(), n);
            if (std::memcmp(buf.data(), disk.data(), n) != 0) {
                std::size_t i = 0;
                while (i < n && buf.data()[i] == disk.data()[i]) ++i;
                throw VerifyError("verification failed: data on " + dev.path() + " differs from the image at byte " +
                                      std::to_string(pos + i) + " — the drive may be faulty or counterfeit",
                                  pos + i);
            }
            pos += n;
            if (progress)
                progress({"verify", pos, result.bytes_written, double(pos) / double(result.bytes_written)});
        }
        result.verified = true;
        result.verify_seconds = seconds_since(t1);
    }
    return result;
}

} // namespace bf
