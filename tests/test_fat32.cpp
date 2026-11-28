#include "support.hpp"

#include <doctest/doctest.h>

using namespace bf;

TEST_CASE("cluster size defaults follow Microsoft's table") {
    CHECK(default_fat32_cluster_size(200 * MiB) == 512);
    CHECK(default_fat32_cluster_size(4 * GiB) == 4096);
    CHECK(default_fat32_cluster_size(16 * GiB) == 8192);
    CHECK(default_fat32_cluster_size(32 * GiB) == 16384);
    CHECK(default_fat32_cluster_size(128 * GiB) == 32768);
}

TEST_CASE("plan_fat32 produces a self-consistent layout") {
    for (std::uint64_t size : {64 * MiB, 300 * MiB, 8 * GiB, 64 * GiB, 1 * TiB}) {
        Fat32Layout L = plan_fat32(size, 512, 0);
        CAPTURE(size);
        CHECK(L.cluster_count >= 65525);
        // The FAT must have an entry for every cluster (+2 reserved entries).
        CHECK(std::uint64_t(L.fat_sectors) * 128 >= std::uint64_t(L.cluster_count) + 2);
        std::uint64_t data_start = L.reserved_sectors + L.fat_count * std::uint64_t(L.fat_sectors);
        CHECK(data_start % L.sectors_per_cluster == 0);  // aligned data region
        CHECK(data_start + std::uint64_t(L.cluster_count) * L.sectors_per_cluster <= L.total_sectors);
    }
}

TEST_CASE("plan_fat32 rejects impossible volumes") {
    CHECK_THROWS_AS(plan_fat32(16 * MiB, 512, 0), Error);        // too few clusters
    CHECK_THROWS_AS(plan_fat32(64 * MiB, 512, 3000), Error);     // not a power of two
    CHECK_THROWS_AS(plan_fat32(64 * MiB, 512, 128 * KiB), Error);
}

TEST_CASE("labels are normalised and validated") {
    CHECK(normalize_fat_label("usb") == "USB        ");
    CHECK(normalize_fat_label("MY DRIVE") == "MY DRIVE   ");
    CHECK_THROWS_AS(normalize_fat_label("TWELVE_CHARS"), Error);
    CHECK_THROWS_AS(normalize_fat_label("a/b"), Error);
}

TEST_CASE("format_fat32 writes a valid boot sector, FSInfo, FATs and label") {
    test::MemoryDevice dev(128 * MiB);
    std::fill(dev.bytes().begin(), dev.bytes().end(), std::uint8_t(0xA5));  // garbage
    Fat32Options o;
    o.label = "Test";
    o.volume_id = 0x12345678;
    Fat32Layout L = format_fat32(dev, 0, dev.size(), o);
    const auto& b = dev.bytes();

    CHECK(b[0] == 0xEB);
    CHECK(le16(&b[11]) == 512);
    CHECK(b[13] == L.sectors_per_cluster);
    CHECK(le16(&b[14]) == L.reserved_sectors);
    CHECK(b[16] == 2);
    CHECK(le16(&b[17]) == 0);  // no fixed root dir on FAT32
    CHECK(le32(&b[32]) == dev.size() / 512);
    CHECK(le32(&b[36]) == L.fat_sectors);
    CHECK(le32(&b[44]) == 2);
    CHECK(le32(&b[67]) == 0x12345678u);
    CHECK(std::string(reinterpret_cast<const char*>(&b[71]), 11) == "TEST       ");
    CHECK(std::string(reinterpret_cast<const char*>(&b[82]), 8) == "FAT32   ");
    CHECK(b[510] == 0x55);
    CHECK(b[511] == 0xAA);
    // Backup boot sector identical to the primary.
    CHECK(std::equal(b.begin(), b.begin() + 512, b.begin() + 6 * 512));

    // FSInfo
    CHECK(le32(&b[512]) == 0x41615252u);
    CHECK(le32(&b[512 + 484]) == 0x61417272u);
    CHECK(le32(&b[512 + 488]) == L.cluster_count - 1);

    // Both FATs start with the media/EOC entries and are otherwise empty.
    for (std::uint32_t f = 0; f < 2; ++f) {
        std::size_t fat = (L.reserved_sectors + f * L.fat_sectors) * 512ull;
        CHECK(le32(&b[fat]) == 0x0FFFFFF8u);
        CHECK(le32(&b[fat + 4]) == 0x0FFFFFFFu);
        CHECK(le32(&b[fat + 8]) == 0x0FFFFFFFu);
        CHECK(le32(&b[fat + 12]) == 0u);
        CHECK(b[fat + L.fat_sectors * 512ull - 1] == 0);
    }

    // Root directory: a single volume-label entry.
    std::size_t root = (L.reserved_sectors + 2ull * L.fat_sectors) * 512;
    CHECK(std::string(reinterpret_cast<const char*>(&b[root]), 11) == "TEST       ");
    CHECK(b[root + 11] == 0x08);
    CHECK(b[root + 32] == 0);
}

TEST_CASE("format_fat32 inside a partition records hidden sectors") {
    test::MemoryDevice dev(96 * MiB);
    LayoutOptions lo;
    Partition p = write_single_partition_table(dev, lo);
    format_fat32(dev, p.first_lba * 512, p.sector_count * 512, {});
    const auto* bs = &dev.bytes()[static_cast<std::size_t>(p.first_lba * 512)];
    CHECK(le32(bs + 28) == p.first_lba);
    CHECK(le32(bs + 32) == p.sector_count);
    // The partition table survived formatting.
    CHECK(read_partition_table(dev).has_value());
}
