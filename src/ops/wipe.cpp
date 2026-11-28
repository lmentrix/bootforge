// SPDX-License-Identifier: MIT
#include <bootforge/block_device.hpp>
#include <bootforge/error.hpp>
#include <bootforge/operations.hpp>
#include <bootforge/util.hpp>

#include <algorithm>

namespace bf {

void wipe_device(BlockDevice& dev, bool full, const ProgressCallback& progress, const std::atomic<bool>* cancel) {
    const std::uint32_t ss = dev.sector_size();
    const std::uint64_t size = dev.size() / ss * ss;
    AlignedBuffer zero(static_cast<std::size_t>(4 * MiB));

    auto zero_range = [&](std::uint64_t from, std::uint64_t to, std::uint64_t& done, std::uint64_t total) {
        while (from < to) {
            if (cancel && cancel->load()) throw Cancelled();
            std::size_t n = static_cast<std::size_t>(std::min<std::uint64_t>(to - from, zero.size()));
            dev.write_at(from, zero.data(), n);
            from += n;
            done += n;
            if (progress) progress({"wipe", done, total, double(done) / double(total)});
        }
    };

    std::uint64_t done = 0;
    if (full || size <= 2 * MiB) {
        zero_range(0, size, done, size);
    } else {
        // Partition tables, boot sectors and most filesystem superblocks live
        // in the first MiB; the GPT backup lives in the last one.
        zero_range(0, MiB, done, 2 * MiB);
        zero_range(size - MiB, size, done, 2 * MiB);
    }
    dev.sync();
    dev.reread_partitions();
}

} // namespace bf
