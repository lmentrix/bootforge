// SPDX-License-Identifier: MIT
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace bf {

class BlockDevice;

enum class PartitionScheme { Mbr, Gpt };
const char* to_string(PartitionScheme s);

using Guid = std::array<std::uint8_t, 16>;

namespace guids {
/// EBD0A0A2-B9E5-4433-87C0-68B6B72699C7 "Microsoft basic data"
extern const Guid basic_data;
/// C12A7328-F81F-11D2-BA4B-00A0C93EC93B "EFI System"
extern const Guid efi_system;
/// 0FC63DAF-8483-4772-8E79-3D69D8477DE4 "Linux filesystem"
extern const Guid linux_filesystem;
} // namespace guids

struct Partition {
    std::uint64_t first_lba = 0;
    std::uint64_t sector_count = 0;
    std::uint8_t mbr_type = 0;     ///< MBR only
    bool bootable = false;         ///< MBR active flag
    Guid type_guid{};              ///< GPT only
    Guid unique_guid{};            ///< GPT only
    std::string name;              ///< GPT only (UTF-8)

    std::string type_description() const;
};

struct PartitionTable {
    PartitionScheme scheme = PartitionScheme::Mbr;
    std::uint32_t sector_size = 512;
    std::uint32_t disk_signature = 0;  ///< MBR only
    Guid disk_guid{};                  ///< GPT only
    std::vector<Partition> partitions;
};

/// Reads an existing MBR or GPT (GPT wins when a protective MBR is present).
std::optional<PartitionTable> read_partition_table(BlockDevice& device);

struct LayoutOptions {
    PartitionScheme scheme = PartitionScheme::Mbr;
    std::uint8_t mbr_type = 0x0C;            ///< FAT32 (LBA)
    Guid gpt_type = guids::basic_data;
    std::string name = "BOOTFORGE";          ///< GPT partition name
    std::uint64_t alignment = 1024 * 1024;   ///< first partition offset / alignment
};

/// Writes a fresh table holding one partition that spans the device.
/// Returns that partition. Existing tables (incl. the GPT backup) are wiped.
Partition write_single_partition_table(BlockDevice& device, const LayoutOptions& options);

/// Human-readable name for an MBR partition type byte.
std::string mbr_type_name(std::uint8_t type);

} // namespace bf
