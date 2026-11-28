// SPDX-License-Identifier: MIT
// Image inspection: ISO 9660 + El Torito, hybrid MBR/GPT, raw disk images.
#include <bootforge/block_device.hpp>
#include <bootforge/error.hpp>
#include <bootforge/image.hpp>
#include <bootforge/util.hpp>

#include <algorithm>
#include <cctype>
#include <functional>
#include <vector>

namespace bf {

const char* to_string(ImageKind k) {
    switch (k) {
    case ImageKind::IsoHybrid: return "ISOHybrid (ISO 9660 + disk partition table)";
    case ImageKind::Iso: return "ISO 9660 (optical-only, not hybrid)";
    case ImageKind::DiskImage: return "Raw disk image";
    case ImageKind::Compressed: return "Compressed image";
    case ImageKind::Unknown: break;
    }
    return "Unknown / raw data";
}

namespace {

constexpr std::uint32_t iso_sector = 2048;

std::string trim_field(const std::uint8_t* p, std::size_t n) {
    std::string s(reinterpret_cast<const char*>(p), n);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\0')) s.pop_back();
    return s;
}

std::string upper(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

struct DirEntry {
    std::string name;  // upper-case, ";1" version stripped
    std::uint32_t extent = 0;
    std::uint32_t length = 0;
    bool directory = false;
};

class IsoReader {
public:
    explicit IsoReader(BlockDevice& dev) : dev_(dev) {}

    std::vector<std::uint8_t> sectors(std::uint64_t lba, std::uint64_t bytes) {
        std::uint64_t off = lba * iso_sector;
        if (off >= dev_.size()) return {};
        bytes = std::min<std::uint64_t>(bytes, dev_.size() - off);
        bytes = std::min<std::uint64_t>(bytes, 16 * MiB);  // sanity cap for hostile images
        std::vector<std::uint8_t> buf(static_cast<std::size_t>(bytes));
        if (!buf.empty()) dev_.read_at(off, buf.data(), buf.size());
        return buf;
    }

    std::vector<DirEntry> list(std::uint32_t extent, std::uint32_t length) {
        std::vector<DirEntry> out;
        auto data = sectors(extent, length);
        std::size_t pos = 0;
        while (pos < data.size()) {
            std::uint8_t len = data[pos];
            if (len == 0) {  // records never straddle sectors: skip to the next one
                pos = (pos / iso_sector + 1) * iso_sector;
                continue;
            }
            if (len < 34 || pos + len > data.size()) break;
            const std::uint8_t* r = &data[pos];
            std::uint8_t name_len = r[32];
            if (33u + name_len <= len) {
                DirEntry e;
                e.extent = le32(r + 2);
                e.length = le32(r + 10);
                e.directory = (r[25] & 0x02) != 0;
                std::string name(reinterpret_cast<const char*>(r + 33), name_len);
                if (!(name_len == 1 && (r[33] == 0 || r[33] == 1))) {  // skip "." and ".."
                    if (auto semi = name.find(';'); semi != std::string::npos) name.resize(semi);
                    if (!name.empty() && name.back() == '.') name.pop_back();
                    e.name = upper(name);
                    out.push_back(e);
                }
            }
            pos += len;
        }
        return out;
    }

    std::optional<DirEntry> find(DirEntry dir, const std::string& path) {
        std::size_t start = 0;
        while (start < path.size()) {
            std::size_t slash = path.find('/', start);
            std::string part = upper(path.substr(start, slash == std::string::npos ? std::string::npos : slash - start));
            start = slash == std::string::npos ? path.size() : slash + 1;
            if (part.empty()) continue;
            if (!dir.directory) return std::nullopt;
            bool found = false;
            for (const auto& e : list(dir.extent, dir.length)) {
                if (e.name == part) { dir = e; found = true; break; }
            }
            if (!found) return std::nullopt;
        }
        return dir;
    }

    /// Walks the tree breadth-first (bounded) to find the largest file.
    std::uint64_t largest_file(const DirEntry& root) {
        std::uint64_t best = 0;
        std::vector<DirEntry> queue{root};
        std::size_t visited = 0;
        while (!queue.empty() && visited < 4096) {
            DirEntry d = queue.back();
            queue.pop_back();
            ++visited;
            for (const auto& e : list(d.extent, d.length)) {
                if (e.directory) queue.push_back(e);
                else best = std::max<std::uint64_t>(best, e.length);
            }
        }
        return best;
    }

private:
    BlockDevice& dev_;
};

std::optional<IsoInfo> inspect_iso(BlockDevice& dev) {
    if (dev.size() < 17ull * iso_sector) return std::nullopt;
    IsoReader rd(dev);
    IsoInfo info;
    bool have_pvd = false;
    DirEntry root;
    std::uint32_t boot_catalog = 0;

    for (std::uint32_t lba = 16; lba < 16 + 64; ++lba) {
        auto vd = rd.sectors(lba, iso_sector);
        if (vd.size() < iso_sector || std::memcmp(&vd[1], "CD001", 5) != 0) break;
        std::uint8_t type = vd[0];
        if (type == 255) break;
        if (type == 0 && std::memcmp(&vd[7], "EL TORITO SPECIFICATION", 23) == 0) {
            info.el_torito = true;
            boot_catalog = le32(&vd[71]);
        } else if (type == 1 && !have_pvd) {
            have_pvd = true;
            info.system_id = trim_field(&vd[8], 32);
            info.volume_id = trim_field(&vd[40], 32);
            info.volume_size = std::uint64_t(le32(&vd[80])) * le16(&vd[128]);
            info.publisher = trim_field(&vd[318], 128);
            info.application = trim_field(&vd[574], 128);
            const std::uint8_t* r = &vd[156];
            root.extent = le32(r + 2);
            root.length = le32(r + 10);
            root.directory = true;
        } else if (type == 2 && vd[88] == 0x25 && vd[89] == 0x2F) {
            info.joliet = true;
        }
    }
    if (!have_pvd) return std::nullopt;

    // ---- El Torito boot catalog ------------------------------------------------
    if (info.el_torito && boot_catalog) {
        auto cat = rd.sectors(boot_catalog, iso_sector);
        if (cat.size() >= 64 && cat[0] == 0x01 && cat[30] == 0x55 && cat[31] == 0xAA) {
            std::uint8_t platform = cat[1];
            bool default_bootable = cat[32] == 0x88;
            if (default_bootable) {
                if (platform == 0x00) info.bios_bootable = true;
                if (platform == 0xEF) info.uefi_bootable = true;
            }
            // Section headers (0x90 = more follow, 0x91 = last) list extra platforms.
            for (std::size_t off = 64; off + 32 <= cat.size();) {
                std::uint8_t hdr = cat[off];
                if (hdr != 0x90 && hdr != 0x91) break;
                std::uint8_t plat = cat[off + 1];
                std::uint16_t count = le16(&cat[off + 2]);
                off += 32;
                for (std::uint16_t i = 0; i < count && off + 32 <= cat.size(); ++i, off += 32) {
                    if (cat[off] == 0x88) {
                        if (plat == 0x00) info.bios_bootable = true;
                        if (plat == 0xEF) info.uefi_bootable = true;
                    }
                }
                if (hdr == 0x91) break;
            }
        }
    }

    // ---- well-known files -------------------------------------------------------
    if (auto efi = rd.find(root, "EFI/BOOT"); efi && efi->directory) {
        info.has_efi_directory = true;
        for (const auto& e : rd.list(efi->extent, efi->length))
            if (!e.directory && e.name.rfind("BOOT", 0) == 0 && e.name.size() > 4 &&
                e.name.substr(e.name.size() - 4) == ".EFI")
                info.efi_loaders.push_back(e.name);
    }
    if (rd.find(root, "SOURCES/INSTALL.WIM") || rd.find(root, "SOURCES/INSTALL.ESD")) {
        info.windows_installer = true;
        info.boot_loader = "Windows Boot Manager";
    } else if (rd.find(root, "BOOTMGR")) {
        info.boot_loader = "Windows Boot Manager";
    } else if (rd.find(root, "ISOLINUX") || rd.find(root, "BOOT/ISOLINUX") || rd.find(root, "SYSLINUX")) {
        info.boot_loader = "ISOLINUX / SYSLINUX";
    } else if (rd.find(root, "BOOT/GRUB") || rd.find(root, "BOOT/GRUB2")) {
        info.boot_loader = "GRUB";
    } else if (rd.find(root, "LOADER/ENTRIES")) {
        info.boot_loader = "systemd-boot";
    }
    info.largest_file = rd.largest_file(root);
    return info;
}

} // namespace

ImageInfo inspect_image(BlockDevice& dev) {
    ImageInfo info;
    info.path = dev.path();
    info.file_size = dev.size();

    std::uint8_t head[16] = {};
    std::size_t n = static_cast<std::size_t>(std::min<std::uint64_t>(sizeof head, dev.size()));
    if (n) dev.read_at(0, head, n);
    info.compression = detect_compression(head, n);
    if (info.compression != Compression::None) {
        info.kind = ImageKind::Compressed;
        if (compression_supported(info.compression))
            info.notes.push_back(std::string(to_string(info.compression)) +
                                 "-compressed: it will be decompressed on the fly while writing");
        else
            info.warnings.push_back(std::string(to_string(info.compression)) +
                                    " compression is not supported by this build — decompress it first");
        return info;
    }

    info.iso = inspect_iso(dev);
    info.partition_table = read_partition_table(dev);

    if (info.iso) {
        info.kind = info.partition_table ? ImageKind::IsoHybrid : ImageKind::Iso;
        const IsoInfo& iso = *info.iso;
        if (info.kind == ImageKind::IsoHybrid) {
            info.notes.push_back("ISOHybrid image: writing it byte-for-byte (dd mode) produces a bootable USB drive");
        } else {
            info.warnings.push_back(
                "This ISO has no hybrid MBR/GPT, so a byte-for-byte copy will usually NOT boot from USB.");
            if (iso.windows_installer)
                info.warnings.push_back("It looks like a Windows installer: these need file-copy (\"ISO mode\") "
                                        "writing, which BootForge does not support yet.");
        }
        if (iso.largest_file >= 4 * GiB)
            info.notes.push_back("Contains a file of " + format_size(iso.largest_file) +
                                 " — larger than FAT32's 4 GiB limit (relevant for file-copy tools)");
        if (iso.uefi_bootable || iso.has_efi_directory) info.notes.push_back("Supports UEFI boot");
        if (iso.bios_bootable) info.notes.push_back("Supports legacy BIOS boot");
        if (iso.volume_size && iso.volume_size > dev.size())
            info.warnings.push_back("Image is smaller than its ISO volume size — the download may be truncated");
    } else if (info.partition_table) {
        info.kind = ImageKind::DiskImage;
        info.notes.push_back(std::string("Raw disk image with a ") + to_string(info.partition_table->scheme) +
                             " partition table — will be written byte-for-byte");
        const auto& t = *info.partition_table;
        for (const auto& p : t.partitions) {
            std::uint64_t end = (p.first_lba + p.sector_count) * t.sector_size;
            if (end > dev.size() && t.scheme == PartitionScheme::Mbr && p.mbr_type != 0xEE) {
                info.warnings.push_back("A partition extends past the end of the image — the image may be truncated");
                break;
            }
        }
    } else {
        info.kind = ImageKind::Unknown;
        info.notes.push_back("No ISO 9660 filesystem or partition table found; the data will be copied as-is");
    }
    return info;
}

ImageInfo inspect_image(const std::string& path) {
    auto dev = BlockDevice::open(path);
    return inspect_image(*dev);
}

} // namespace bf
