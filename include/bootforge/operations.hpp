// SPDX-License-Identifier: MIT
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace bf {

class BlockDevice;

/// Progress snapshot handed to callbacks by every long-running operation.
struct Progress {
    std::string phase;          ///< "write", "verify", "pass 1/4: write 0xAA", ...
    std::uint64_t bytes = 0;    ///< bytes processed in this phase
    std::uint64_t total = 0;    ///< expected bytes in this phase (0 = unknown)
    double fraction = 0.0;      ///< 0..1 best estimate, also for compressed input
};
using ProgressCallback = std::function<void(const Progress&)>;

// ---- image writing ----------------------------------------------------------

struct WriteOptions {
    std::size_t block_size = 4 * 1024 * 1024;  ///< I/O chunk size
    bool verify = true;                        ///< read back and compare
    std::string hash_algorithm = "sha256";     ///< digest of the written data ("" = none)
    const std::atomic<bool>* cancel = nullptr; ///< set to true to abort
};

struct WriteResult {
    std::uint64_t bytes_written = 0;
    std::string digest;          ///< hex digest of the image data
    bool verified = false;
    double write_seconds = 0;
    double verify_seconds = 0;
};

/// Streams `image_path` (raw, .gz, .xz or .zst) onto `device`, byte for byte
/// ("dd mode"), then optionally re-reads the device and compares.
WriteResult write_image(const std::string& image_path, BlockDevice& device,
                        const WriteOptions& options, const ProgressCallback& progress = {});

// ---- surface scan / fake-capacity detection ---------------------------------

struct BadBlockOptions {
    int passes = 1;                     ///< 1..4 patterns
    std::size_t block_size = 1024 * 1024;
    bool quick = false;                 ///< probe ~512 spread-out blocks only (fake-drive check)
    std::uint64_t limit = 0;            ///< test only the first N bytes (0 = whole device)
    const std::atomic<bool>* cancel = nullptr;
};

struct BadBlockReport {
    std::uint64_t bytes_tested = 0;
    std::uint64_t block_size = 0;
    std::vector<std::uint64_t> bad_blocks;  ///< byte offsets of failing blocks
    std::uint64_t read_errors = 0;
    std::uint64_t write_errors = 0;
    std::uint64_t corrupt_blocks = 0;
    /// If data written near the end of the device showed up elsewhere, or the
    /// drive fails beyond some point, this is the estimated real capacity.
    std::uint64_t suspected_real_capacity = 0;
    bool ok() const { return bad_blocks.empty(); }
};

/// DESTRUCTIVE: writes unique per-block patterns and reads them back.
BadBlockReport check_bad_blocks(BlockDevice& device, const BadBlockOptions& options,
                                const ProgressCallback& progress = {});

// ---- wiping -----------------------------------------------------------------

/// Zeroes partition tables & filesystem signatures (first and last MiB).
/// With `full` the whole device is zeroed.
void wipe_device(BlockDevice& device, bool full, const ProgressCallback& progress = {},
                 const std::atomic<bool>* cancel = nullptr);

} // namespace bf
