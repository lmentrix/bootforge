// SPDX-License-Identifier: MIT
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace bf {

struct OpenOptions {
    bool write = false;      ///< open read-write
    bool create = false;     ///< create a regular file if it does not exist
    std::uint64_t create_size = 0; ///< extend a newly-created / empty file to this size
    bool exclusive = true;   ///< refuse block devices that are in use (Linux O_EXCL, Windows volume lock)
};

/// Random-access byte storage: a physical drive, a partition or a plain image
/// file. Everything in libbootforge that touches storage goes through this
/// interface, which also makes it trivial to substitute fakes in tests.
class BlockDevice {
public:
    virtual ~BlockDevice() = default;

    /// Opens a device path (/dev/sdb, /dev/rdisk4, \\.\PhysicalDrive2) or file.
    static std::unique_ptr<BlockDevice> open(const std::string& path, const OpenOptions& options = {});

    virtual const std::string& path() const = 0;
    /// Capacity in bytes.
    virtual std::uint64_t size() const = 0;
    /// Logical sector size (512 for regular files).
    virtual std::uint32_t sector_size() const = 0;
    /// True for real devices, false for regular files.
    virtual bool is_device() const = 0;

    /// Reads exactly `size` bytes at `offset` (throws on short read).
    virtual void read_at(std::uint64_t offset, void* buffer, std::size_t size) = 0;
    /// Writes exactly `size` bytes at `offset`.
    virtual void write_at(std::uint64_t offset, const void* buffer, std::size_t size) = 0;
    /// Flushes OS and device write caches.
    virtual void sync() = 0;
    /// Drops cached pages so subsequent reads hit the medium (best effort).
    virtual void drop_caches() {}
    /// Asks the OS to re-read the partition table (best effort).
    virtual void reread_partitions() {}
};

} // namespace bf
