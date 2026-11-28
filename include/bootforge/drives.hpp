// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace bf {

enum class BusType { Unknown, Usb, Sata, Nvme, Scsi, Mmc, Virtual };
const char* to_string(BusType bus);

/// A whole physical drive as reported by the operating system.
struct DriveInfo {
    std::string path;          ///< /dev/sdb, /dev/disk4, \\.\PhysicalDrive2
    std::string name;          ///< sdb, disk4, PhysicalDrive2
    std::string vendor;
    std::string model;
    BusType bus = BusType::Unknown;
    std::uint64_t size = 0;
    std::uint32_t sector_size = 512;
    bool removable = false;    ///< removable media or hot-pluggable bus
    bool system = false;       ///< holds the running OS / swap — never write!
    bool read_only = false;
    std::vector<std::string> mountpoints;

    /// "SanDisk Ultra" or a fallback.
    std::string display_name() const;
    /// Removable, not a system disk, not read-only — safe to offer by default.
    bool is_candidate() const { return removable && !system && !read_only; }
};

/// Enumerates drives. With `include_all` false only USB/removable drives are returned.
std::vector<DriveInfo> list_drives(bool include_all = false);

/// Looks up the drive behind `path`; nullopt if it is not a whole drive
/// (e.g. a regular file or a partition).
std::optional<DriveInfo> find_drive(const std::string& path);

/// Unmounts every filesystem on the drive. Throws on failure.
void unmount_drive(const DriveInfo& drive);

} // namespace bf
