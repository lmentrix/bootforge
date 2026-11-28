// SPDX-License-Identifier: MIT
// MBR and GPT reading / writing.
#include <bootforge/block_device.hpp>
#include <bootforge/error.hpp>
#include <bootforge/hash.hpp>
#include <bootforge/partition.hpp>
#include <bootforge/util.hpp>

#include <algorithm>
#include <vector>

namespace bf {

namespace guids {
const Guid basic_data = {0xA2, 0xA0, 0xD0, 0xEB, 0xE5, 0xB9, 0x33, 0x44,
                         0x87, 0xC0, 0x68, 0xB6, 0xB7, 0x26, 0x99, 0xC7};
const Guid efi_system = {0x28, 0x73, 0x2A, 0xC1, 0x1F, 0xF8, 0xD2, 0x11,
                         0xBA, 0x4B, 0x00, 0xA0, 0xC9, 0x3E, 0xC9, 0x3B};
const Guid linux_filesystem = {0xAF, 0x3D, 0xC6, 0x0F, 0x83, 0x84, 0x72, 0x47,
                               0x8E, 0x79, 0x3D, 0x69, 0xD8, 0x47, 0x7D, 0xE4};
} // namespace guids

const char* to_string(PartitionScheme s) { return s == PartitionScheme::Gpt ? "GPT" : "MBR"; }

std::string mbr_type_name(std::uint8_t t) {
    switch (t) {
    case 0x00: return "Empty";
    case 0x01: return "FAT12";
    case 0x04: case 0x06: case 0x0E: return "FAT16";
    case 0x05: case 0x0F: return "Extended";
    case 0x07: return "NTFS/exFAT";
    case 0x0B: case 0x0C: return "FAT32";
    case 0x17: return "Hidden NTFS";
    case 0x1C: return "Hidden FAT32";
    case 0x27: return "Windows RE";
    case 0x82: return "Linux swap";
    case 0x83: return "Linux";
    case 0x8E: return "Linux LVM";
    case 0x96: return "ISO 9660";
    case 0xA5: return "FreeBSD";
    case 0xCD: return "ISO 9660 (hybrid)";
    case 0xDA: return "Non-FS data";
    case 0xA8: return "Apple UFS";
    case 0xAF: return "Apple HFS+";
    case 0xEE: return "GPT protective";
    case 0xEF: return "EFI System";
    case 0xFD: return "Linux RAID";
    default: break;
    }
    char buf[16];
    std::snprintf(buf, sizeof buf, "Type 0x%02X", t);
    return buf;
}

namespace {

struct KnownGuid { const char* text; const char* name; };
const KnownGuid known_guids[] = {
    {"C12A7328-F81F-11D2-BA4B-00A0C93EC93B", "EFI System"},
    {"EBD0A0A2-B9E5-4433-87C0-68B6B72699C7", "Basic data"},
    {"E3C9E316-0B5C-4DB8-817D-F92DF00215AE", "Microsoft reserved"},
    {"DE94BBA4-06D1-4D40-A16A-BFD50179D6AC", "Windows recovery"},
    {"0FC63DAF-8483-4772-8E79-3D69D8477DE4", "Linux filesystem"},
    {"4F68BCE3-E8CD-4DB1-96E7-FBCAF984B709", "Linux root (x86-64)"},
    {"B921B045-1DF0-41C3-AF44-4C6F280D3FAE", "Linux root (ARM64)"},
    {"0657FD6D-A4AB-43C4-84E5-0933C84B4F4F", "Linux swap"},
    {"E6D6D379-F507-44C2-A23C-238F2A3DF928", "Linux LVM"},
    {"21686148-6449-6E6F-744E-656564454649", "BIOS boot"},
    {"48465300-0000-11AA-AA11-00306543ECAC", "Apple HFS+"},
    {"7C3457EF-0000-11AA-AA11-00306543ECAC", "Apple APFS"},
};

void write_zeros(BlockDevice& dev, std::uint64_t offset, std::uint64_t size) {
    AlignedBuffer zero(static_cast<std::size_t>(std::min<std::uint64_t>(size, MiB)));
    while (size) {
        std::size_t n = static_cast<std::size_t>(std::min<std::uint64_t>(size, zero.size()));
        dev.write_at(offset, zero.data(), n);
        offset += n;
        size -= n;
    }
}

std::string utf16le_to_utf8(const std::uint8_t* p, std::size_t units) {
    std::string out;
    for (std::size_t i = 0; i < units; ++i) {
        std::uint32_t c = le16(p + 2 * i);
        if (c == 0) break;
        if (c >= 0xD800 && c < 0xDC00 && i + 1 < units) {
            std::uint32_t lo = le16(p + 2 * (i + 1));
            c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00);
            ++i;
        }
        if (c < 0x80) out += static_cast<char>(c);
        else if (c < 0x800) { out += static_cast<char>(0xC0 | (c >> 6)); out += static_cast<char>(0x80 | (c & 0x3F)); }
        else if (c < 0x10000) {
            out += static_cast<char>(0xE0 | (c >> 12));
            out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (c & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (c >> 18));
            out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (c & 0x3F));
        }
    }
    return out;
}

std::optional<PartitionTable> read_gpt(BlockDevice& dev, std::uint32_t ss) {
    if (dev.size() < 3ull * ss) return std::nullopt;
    std::vector<std::uint8_t> hdr(ss);
    dev.read_at(ss, hdr.data(), ss);
    if (std::memcmp(hdr.data(), "EFI PART", 8) != 0) return std::nullopt;
    std::uint32_t hsize = le32(&hdr[12]);
    if (hsize < 92 || hsize > ss) return std::nullopt;
    std::uint32_t want = le32(&hdr[16]);
    std::vector<std::uint8_t> tmp(hdr.begin(), hdr.begin() + hsize);
    put_le32(&tmp[16], 0);
    if (crc32(tmp.data(), hsize) != want) return std::nullopt;

    PartitionTable t;
    t.scheme = PartitionScheme::Gpt;
    t.sector_size = ss;
    std::copy(hdr.begin() + 56, hdr.begin() + 72, t.disk_guid.begin());
    std::uint64_t entries_lba = le64(&hdr[72]);
    std::uint32_t count = le32(&hdr[80]);
    std::uint32_t esize = le32(&hdr[84]);
    if (esize < 128 || count > 1024) return std::nullopt;
    std::vector<std::uint8_t> ents(static_cast<std::size_t>(round_up(std::uint64_t(count) * esize, ss)));
    if (entries_lba * ss + ents.size() > dev.size()) return std::nullopt;
    dev.read_at(entries_lba * ss, ents.data(), ents.size());
    if (crc32(ents.data(), std::size_t(count) * esize) != le32(&hdr[88])) return std::nullopt;

    for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint8_t* e = &ents[std::size_t(i) * esize];
        Guid type;
        std::copy(e, e + 16, type.begin());
        if (std::all_of(type.begin(), type.end(), [](std::uint8_t b) { return b == 0; })) continue;
        Partition p;
        p.type_guid = type;
        std::copy(e + 16, e + 32, p.unique_guid.begin());
        p.first_lba = le64(e + 32);
        std::uint64_t last = le64(e + 40);
        p.sector_count = last >= p.first_lba ? last - p.first_lba + 1 : 0;
        p.name = utf16le_to_utf8(e + 56, 36);
        t.partitions.push_back(p);
    }
    return t;
}

} // namespace

std::string Partition::type_description() const {
    bool gpt = std::any_of(type_guid.begin(), type_guid.end(), [](std::uint8_t b) { return b != 0; });
    if (!gpt) return mbr_type_name(mbr_type);
    std::string g = format_guid(type_guid);
    for (const auto& k : known_guids)
        if (g == k.text) return k.name;
    return g;
}

std::optional<PartitionTable> read_partition_table(BlockDevice& dev) {
    if (dev.size() < 512) return std::nullopt;
    std::uint8_t mbr[512];
    dev.read_at(0, mbr, 512);

    // GPT: try the device's logical sector size first, then the other common one.
    std::uint32_t sizes[] = {dev.sector_size(), dev.sector_size() == 512 ? 4096u : 512u};
    for (std::uint32_t ss : sizes)
        if (auto g = read_gpt(dev, ss)) return g;

    if (mbr[510] != 0x55 || mbr[511] != 0xAA) return std::nullopt;
    PartitionTable t;
    t.scheme = PartitionScheme::Mbr;
    t.sector_size = 512;
    t.disk_signature = le32(&mbr[440]);
    for (int i = 0; i < 4; ++i) {
        const std::uint8_t* e = &mbr[446 + 16 * i];
        // A valid entry has status 0x00 or 0x80; anything else means this
        // "MBR" is really a filesystem boot sector (e.g. a bare FAT volume).
        if (e[0] != 0x00 && e[0] != 0x80) return std::nullopt;
        if (e[4] == 0) continue;
        Partition p;
        p.bootable = e[0] == 0x80;
        p.mbr_type = e[4];
        p.first_lba = le32(e + 8);
        p.sector_count = le32(e + 12);
        if (p.sector_count == 0) continue;
        t.partitions.push_back(p);
    }
    if (t.partitions.empty()) return std::nullopt;
    return t;
}

Partition write_single_partition_table(BlockDevice& dev, const LayoutOptions& opt) {
    const std::uint32_t ss = dev.sector_size();
    const std::uint64_t total = dev.size() / ss;
    const std::uint64_t align = std::max<std::uint64_t>(opt.alignment / ss, 1);
    if (total < align + 2048 + 34) throw Error("device is too small to partition");

    // Wipe old tables, boot sectors and the GPT backup at the end of the disk.
    write_zeros(dev, 0, std::min<std::uint64_t>(dev.size(), opt.alignment));
    std::uint64_t tail = std::min<std::uint64_t>(MiB, dev.size());
    write_zeros(dev, (dev.size() - tail) / ss * ss, tail);

    std::vector<std::uint8_t> sector(ss, 0);
    Partition part;
    part.first_lba = align;

    if (opt.scheme == PartitionScheme::Mbr) {
        std::uint64_t count = (total - align) / align * align;  // keep the end aligned too
        if (count > 0xFFFFFFFFull)
            throw Error("device is larger than 2 TiB — MBR cannot address it, use --scheme gpt");
        part.sector_count = count;
        part.mbr_type = opt.mbr_type;
        part.bootable = true;

        std::uint8_t* m = sector.data();
        std::uint32_t sig = 0;
        random_bytes(&sig, sizeof sig);
        put_le32(m + 440, sig);
        std::uint8_t* e = m + 446;
        e[0] = 0x80;
        e[1] = 0xFE; e[2] = 0xFF; e[3] = 0xFF;  // CHS: "use LBA"
        e[4] = opt.mbr_type;
        e[5] = 0xFE; e[6] = 0xFF; e[7] = 0xFF;
        put_le32(e + 8, static_cast<std::uint32_t>(part.first_lba));
        put_le32(e + 12, static_cast<std::uint32_t>(count));
        m[510] = 0x55; m[511] = 0xAA;
        dev.write_at(0, sector.data(), ss);
        dev.sync();
        return part;
    }

    // ---- GPT ----------------------------------------------------------------
    const std::uint32_t n_entries = 128, esize = 128;
    const std::uint64_t entry_sectors = round_up(n_entries * esize, ss) / ss;
    const std::uint64_t first_usable = 2 + entry_sectors;
    const std::uint64_t last_usable = total - 2 - entry_sectors;
    std::uint64_t last = (last_usable + 1) / align * align - 1;
    if (last < part.first_lba) last = last_usable;
    part.sector_count = last - part.first_lba + 1;
    part.type_guid = opt.gpt_type;
    part.unique_guid = random_guid();
    part.name = opt.name;

    std::vector<std::uint8_t> entries(static_cast<std::size_t>(entry_sectors * ss), 0);
    std::uint8_t* e = entries.data();
    std::copy(part.type_guid.begin(), part.type_guid.end(), e);
    std::copy(part.unique_guid.begin(), part.unique_guid.end(), e + 16);
    put_le64(e + 32, part.first_lba);
    put_le64(e + 40, last);
    for (std::size_t i = 0; i < opt.name.size() && i < 36; ++i)
        put_le16(e + 56 + 2 * i, static_cast<std::uint8_t>(opt.name[i]));  // ASCII subset
    std::uint32_t entries_crc = crc32(entries.data(), n_entries * esize);

    Guid disk_guid = random_guid();
    auto make_header = [&](std::uint64_t my_lba, std::uint64_t alt_lba, std::uint64_t entries_lba) {
        std::vector<std::uint8_t> h(ss, 0);
        std::memcpy(h.data(), "EFI PART", 8);
        put_le32(&h[8], 0x00010000);
        put_le32(&h[12], 92);
        put_le64(&h[24], my_lba);
        put_le64(&h[32], alt_lba);
        put_le64(&h[40], first_usable);
        put_le64(&h[48], last_usable);
        std::copy(disk_guid.begin(), disk_guid.end(), h.begin() + 56);
        put_le64(&h[72], entries_lba);
        put_le32(&h[80], n_entries);
        put_le32(&h[84], esize);
        put_le32(&h[88], entries_crc);
        put_le32(&h[16], crc32(h.data(), 92));
        return h;
    };

    // Protective MBR.
    std::uint8_t* m = sector.data();
    std::uint8_t* pe = m + 446;
    pe[1] = 0x00; pe[2] = 0x02; pe[3] = 0x00;
    pe[4] = 0xEE;
    pe[5] = 0xFF; pe[6] = 0xFF; pe[7] = 0xFF;
    put_le32(pe + 8, 1);
    put_le32(pe + 12, static_cast<std::uint32_t>(std::min<std::uint64_t>(total - 1, 0xFFFFFFFFull)));
    m[510] = 0x55; m[511] = 0xAA;
    dev.write_at(0, sector.data(), ss);

    auto primary = make_header(1, total - 1, 2);
    auto backup = make_header(total - 1, 1, total - 1 - entry_sectors);
    dev.write_at(std::uint64_t(ss), primary.data(), ss);
    dev.write_at(2ull * ss, entries.data(), entries.size());
    dev.write_at((total - 1 - entry_sectors) * ss, entries.data(), entries.size());
    dev.write_at((total - 1) * ss, backup.data(), ss);
    dev.sync();
    return part;
}

} // namespace bf
