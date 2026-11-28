// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>
#include <functional>
#include <string>

namespace bf {

class BlockDevice;

struct Fat32Options {
    std::string label = "BOOTFORGE";  ///< up to 11 chars, upper-cased
    std::uint32_t cluster_size = 0;   ///< bytes; 0 = choose automatically
    std::uint32_t volume_id = 0;      ///< 0 = random
};

struct Fat32Layout {
    std::uint32_t bytes_per_sector = 512;
    std::uint32_t sectors_per_cluster = 0;
    std::uint32_t reserved_sectors = 32;
    std::uint32_t fat_count = 2;
    std::uint32_t fat_sectors = 0;
    std::uint32_t total_sectors = 0;
    std::uint32_t cluster_count = 0;
    std::uint32_t volume_id = 0;
    std::uint32_t cluster_bytes() const { return bytes_per_sector * sectors_per_cluster; }
};

/// Default cluster size for a volume of `volume_bytes` (Microsoft's table).
std::uint32_t default_fat32_cluster_size(std::uint64_t volume_bytes);

/// Computes the on-disk layout without writing anything. Throws if the volume
/// is too small or too large for FAT32 with the requested cluster size.
Fat32Layout plan_fat32(std::uint64_t volume_bytes, std::uint32_t sector_size, std::uint32_t cluster_size);

/// Creates an empty FAT32 filesystem in [offset, offset + size) of `device`.
/// `progress(fraction)` is called while the FATs are being zeroed.
Fat32Layout format_fat32(BlockDevice& device, std::uint64_t offset, std::uint64_t size,
                         const Fat32Options& options,
                         const std::function<void(double)>& progress = {});

/// Normalises a label to the 11-character FAT form; throws on invalid chars.
std::string normalize_fat_label(const std::string& label);

} // namespace bf
