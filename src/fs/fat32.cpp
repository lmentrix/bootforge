// SPDX-License-Identifier: MIT
// FAT32 formatter, following Microsoft's "FAT: General Overview of On-Disk
// Format" (fatgen103) specification.
#include <bootforge/block_device.hpp>
#include <bootforge/error.hpp>
#include <bootforge/fat32.hpp>
#include <bootforge/util.hpp>

#include <algorithm>
#include <cctype>
#include <ctime>
#include <vector>

namespace bf {
namespace {

constexpr std::uint32_t min_clusters = 65525;     // fewer = FAT16 by definition
constexpr std::uint32_t max_clusters = 0x0FFFFFF5; // 28-bit cluster numbers

// x86 real-mode stub placed in the boot sector: prints a message and halts,
// so booting from a data-only stick fails politely instead of hanging.
//   cli; xor ax,ax; mov ds,ax; mov ss,ax; mov sp,0x7C00; sti
//   mov si,msg; .l: lodsb; test al,al; jz .h; mov ah,0x0E; int 0x10; jmp .l
//   .h: hlt; jmp .h
constexpr std::uint8_t boot_code[] = {
    0xFA, 0x31, 0xC0, 0x8E, 0xD8, 0x8E, 0xD0, 0xBC, 0x00, 0x7C, 0xFB,
    0xBE, 0x76, 0x7C, 0xAC, 0x84, 0xC0, 0x74, 0x06, 0xB4, 0x0E, 0xCD, 0x10,
    0xEB, 0xF5, 0xF4, 0xEB, 0xFD};
constexpr char boot_message[] =
    "\r\nThis drive was formatted by BootForge and is not bootable.\r\n"
    "Remove it and press Ctrl+Alt+Del to restart.\r\n";

std::uint16_t fat_time(const std::tm& t) {
    return static_cast<std::uint16_t>((t.tm_hour << 11) | (t.tm_min << 5) | (t.tm_sec / 2));
}
std::uint16_t fat_date(const std::tm& t) {
    int year = std::max(0, t.tm_year + 1900 - 1980);
    return static_cast<std::uint16_t>((year << 9) | ((t.tm_mon + 1) << 5) | t.tm_mday);
}

} // namespace

std::string normalize_fat_label(const std::string& label) {
    if (label.size() > 11) throw Error("FAT volume labels are limited to 11 characters");
    std::string out;
    for (char ch : label) {
        auto c = static_cast<unsigned char>(ch);
        if (c < 0x20 || c > 0x7E || std::string_view("\"*+,./:;<=>?[\\]|").find(ch) != std::string_view::npos)
            throw Error(std::string("invalid character '") + ch + "' in FAT volume label");
        out += static_cast<char>(std::toupper(c));
    }
    out.resize(11, ' ');
    return out;
}

std::uint32_t default_fat32_cluster_size(std::uint64_t bytes) {
    if (bytes <= 260 * MiB) return 512;
    if (bytes <= 8 * GiB) return 4096;
    if (bytes <= 16 * GiB) return 8192;
    if (bytes <= 32 * GiB) return 16384;
    return 32768;
}

Fat32Layout plan_fat32(std::uint64_t volume_bytes, std::uint32_t sector_size, std::uint32_t cluster_size) {
    if (sector_size < 512 || sector_size > 4096 || (sector_size & (sector_size - 1)))
        throw Error("unsupported sector size " + std::to_string(sector_size));
    if (cluster_size == 0) cluster_size = std::max(default_fat32_cluster_size(volume_bytes), sector_size);
    if (cluster_size < sector_size || cluster_size > 64 * KiB || (cluster_size & (cluster_size - 1)))
        throw Error("cluster size must be a power of two between the sector size and 64 KiB");

    Fat32Layout L;
    L.bytes_per_sector = sector_size;
    L.sectors_per_cluster = cluster_size / sector_size;
    std::uint64_t total = volume_bytes / sector_size;
    if (total > 0xFFFFFFFFull) throw Error("volume is too large for FAT32 (max 2 TiB with 512-byte sectors)");
    L.total_sectors = static_cast<std::uint32_t>(total);

    // Solve for the FAT size: each cluster needs 4 bytes in each FAT copy.
    std::uint64_t entries_per_sector = sector_size / 4;
    std::uint64_t fat = 1;
    for (int it = 0; it < 64; ++it) {
        std::uint64_t data = total - L.reserved_sectors - L.fat_count * fat;
        std::uint64_t clusters = data / L.sectors_per_cluster;
        std::uint64_t need = (clusters + 2 + entries_per_sector - 1) / entries_per_sector;
        if (need <= fat) break;
        fat = need;
    }
    // Pad the reserved area so the data region starts on a cluster boundary;
    // flash media reward aligned writes.
    std::uint64_t meta = L.reserved_sectors + L.fat_count * fat;
    std::uint64_t pad = (L.sectors_per_cluster - meta % L.sectors_per_cluster) % L.sectors_per_cluster;
    L.reserved_sectors += static_cast<std::uint32_t>(pad);

    if (total <= L.reserved_sectors + L.fat_count * fat) throw Error("volume is too small for FAT32");
    std::uint64_t clusters = (total - L.reserved_sectors - L.fat_count * fat) / L.sectors_per_cluster;
    if (clusters < min_clusters)
        throw Error("volume is too small for FAT32 with " + format_size(cluster_size) +
                    " clusters (needs at least 65525 clusters) — try a smaller --cluster-size");
    if (clusters > max_clusters) throw Error("too many clusters for FAT32 — use a larger --cluster-size");
    L.fat_sectors = static_cast<std::uint32_t>(fat);
    L.cluster_count = static_cast<std::uint32_t>(clusters);
    return L;
}

Fat32Layout format_fat32(BlockDevice& dev, std::uint64_t offset, std::uint64_t size,
                         const Fat32Options& opt, const std::function<void(double)>& progress) {
    const std::uint32_t ss = dev.sector_size();
    if (offset % ss) throw Error("FAT32 volume offset must be sector-aligned");
    if (offset + size > dev.size()) throw Error("FAT32 volume extends past the end of the device");

    Fat32Layout L = plan_fat32(size, ss, opt.cluster_size);
    L.volume_id = opt.volume_id;
    if (!L.volume_id) random_bytes(&L.volume_id, sizeof L.volume_id);
    const std::string label = opt.label.empty() ? std::string("NO NAME    ") : normalize_fat_label(opt.label);

    // ---- boot sector ----------------------------------------------------------
    std::vector<std::uint8_t> bs(ss, 0);
    std::uint8_t* b = bs.data();
    b[0] = 0xEB; b[1] = 0x58; b[2] = 0x90;
    std::memcpy(b + 3, "MSWIN4.1", 8);               // the most compatible OEM name
    put_le16(b + 11, static_cast<std::uint16_t>(ss));
    b[13] = static_cast<std::uint8_t>(L.sectors_per_cluster);
    put_le16(b + 14, static_cast<std::uint16_t>(L.reserved_sectors));
    b[16] = static_cast<std::uint8_t>(L.fat_count);
    b[21] = 0xF8;                                     // fixed media
    put_le16(b + 24, 63);                             // sectors per track (legacy CHS)
    put_le16(b + 26, 255);                            // heads
    put_le32(b + 28, static_cast<std::uint32_t>(offset / ss));  // hidden sectors
    put_le32(b + 32, L.total_sectors);
    put_le32(b + 36, L.fat_sectors);
    put_le32(b + 44, 2);                              // root directory cluster
    put_le16(b + 48, 1);                              // FSInfo sector
    put_le16(b + 50, 6);                              // backup boot sector
    b[64] = 0x80;                                     // BIOS drive number
    b[66] = 0x29;                                     // extended boot signature
    put_le32(b + 67, L.volume_id);
    std::memcpy(b + 71, label.data(), 11);
    std::memcpy(b + 82, "FAT32   ", 8);
    std::memcpy(b + 90, boot_code, sizeof boot_code);
    std::memcpy(b + 90 + sizeof boot_code, boot_message, sizeof boot_message);
    b[510] = 0x55; b[511] = 0xAA;

    // ---- FSInfo ---------------------------------------------------------------
    std::vector<std::uint8_t> fsi(ss, 0);
    put_le32(&fsi[0], 0x41615252);
    put_le32(&fsi[484], 0x61417272);
    put_le32(&fsi[488], L.cluster_count - 1);         // root dir uses one cluster
    put_le32(&fsi[492], 3);                           // next free hint
    put_le32(&fsi[508], 0xAA550000);

    // ---- zero reserved area + FATs + root cluster -----------------------------
    const std::uint64_t meta_bytes =
        (std::uint64_t(L.reserved_sectors) + std::uint64_t(L.fat_count) * L.fat_sectors) * ss + L.cluster_bytes();
    {
        AlignedBuffer zero(static_cast<std::size_t>(std::min<std::uint64_t>(meta_bytes, 4 * MiB)));
        std::uint64_t done = 0;
        while (done < meta_bytes) {
            std::size_t n = static_cast<std::size_t>(std::min<std::uint64_t>(meta_bytes - done, zero.size()));
            dev.write_at(offset + done, zero.data(), n);
            done += n;
            if (progress) progress(static_cast<double>(done) / static_cast<double>(meta_bytes));
        }
    }

    dev.write_at(offset, bs.data(), ss);
    dev.write_at(offset + 1ull * ss, fsi.data(), ss);
    dev.write_at(offset + 6ull * ss, bs.data(), ss);
    dev.write_at(offset + 7ull * ss, fsi.data(), ss);
    // Sector 2 of each boot record copy carries the 0xAA55 signature too.
    std::vector<std::uint8_t> sig(ss, 0);
    sig[510] = 0x55; sig[511] = 0xAA;
    dev.write_at(offset + 2ull * ss, sig.data(), ss);
    dev.write_at(offset + 8ull * ss, sig.data(), ss);

    // ---- FAT[0..2] ------------------------------------------------------------
    std::uint8_t fat_head[12];
    put_le32(fat_head + 0, 0x0FFFFFF8);   // media descriptor
    put_le32(fat_head + 4, 0x0FFFFFFF);   // clean shutdown, no errors
    put_le32(fat_head + 8, 0x0FFFFFFF);   // root directory: end of chain
    std::vector<std::uint8_t> fat_sector(ss, 0);
    std::memcpy(fat_sector.data(), fat_head, sizeof fat_head);
    for (std::uint32_t i = 0; i < L.fat_count; ++i) {
        std::uint64_t fat_off = offset + (std::uint64_t(L.reserved_sectors) + std::uint64_t(i) * L.fat_sectors) * ss;
        dev.write_at(fat_off, fat_sector.data(), ss);
    }

    // ---- root directory: volume label entry ------------------------------------
    std::uint64_t root_off =
        offset + (std::uint64_t(L.reserved_sectors) + std::uint64_t(L.fat_count) * L.fat_sectors) * ss;
    if (!opt.label.empty()) {
        std::vector<std::uint8_t> root(ss, 0);
        std::memcpy(root.data(), label.data(), 11);
        root[11] = 0x08;  // ATTR_VOLUME_ID
        std::time_t now = std::time(nullptr);
        std::tm tm{};
#ifdef _WIN32
        localtime_s(&tm, &now);
#else
        localtime_r(&now, &tm);
#endif
        put_le16(&root[22], fat_time(tm));
        put_le16(&root[24], fat_date(tm));
        dev.write_at(root_off, root.data(), ss);
    }
    dev.sync();
    return L;
}

} // namespace bf
