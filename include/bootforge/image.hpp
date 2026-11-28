// SPDX-License-Identifier: MIT
#pragma once

#include <bootforge/image_source.hpp>
#include <bootforge/partition.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace bf {

class BlockDevice;

enum class ImageKind {
    Unknown,      ///< no recognisable structure — written byte-for-byte anyway
    IsoHybrid,    ///< ISO 9660 that also carries an MBR/GPT: dd-mode bootable
    Iso,          ///< pure ISO 9660 (optical only) — needs file-copy mode to boot from USB
    DiskImage,    ///< raw disk image with an MBR or GPT (e.g. Raspberry Pi .img)
    Compressed,   ///< compressed; structure not inspected
};
const char* to_string(ImageKind k);

struct IsoInfo {
    std::string volume_id;
    std::string system_id;
    std::string publisher;
    std::string application;
    std::uint64_t volume_size = 0;     ///< bytes, from the PVD
    bool el_torito = false;
    bool bios_bootable = false;        ///< El Torito x86 entry
    bool uefi_bootable = false;        ///< El Torito EFI entry
    bool has_efi_directory = false;    ///< /EFI/BOOT exists
    std::vector<std::string> efi_loaders; ///< BOOTX64.EFI, BOOTAA64.EFI, ...
    bool joliet = false;
    std::string boot_loader;           ///< "ISOLINUX", "GRUB", "Windows Boot Manager", ...
    bool windows_installer = false;    ///< /sources/install.wim|esd
    std::uint64_t largest_file = 0;    ///< bytes (FAT32 limit is 4 GiB - 1)
};

struct ImageInfo {
    std::string path;
    std::uint64_t file_size = 0;
    Compression compression = Compression::None;
    ImageKind kind = ImageKind::Unknown;
    std::optional<IsoInfo> iso;
    std::optional<PartitionTable> partition_table;
    std::vector<std::string> notes;     ///< informational remarks
    std::vector<std::string> warnings;  ///< things the user should know before writing
};

/// Inspects an image file (or a device) without modifying it.
ImageInfo inspect_image(const std::string& path);
ImageInfo inspect_image(BlockDevice& device);

} // namespace bf
