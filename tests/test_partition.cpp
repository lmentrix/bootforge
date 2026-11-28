#include "support.hpp"

#include <doctest/doctest.h>

using namespace bf;

TEST_CASE("MBR: single aligned FAT32 partition round-trips") {
    test::MemoryDevice dev(64 * MiB);
    dev.bytes()[dev.bytes().size() - 1] = 0xFF;  // stale data the wipe must clear
    LayoutOptions lo;
    lo.scheme = PartitionScheme::Mbr;
    Partition p = write_single_partition_table(dev, lo);
    CHECK(p.first_lba == 2048);
    CHECK((p.first_lba + p.sector_count) % 2048 == 0);
    CHECK(dev.bytes()[510] == 0x55);
    CHECK(dev.bytes()[511] == 0xAA);
    CHECK(dev.bytes()[446] == 0x80);
    CHECK(dev.bytes()[446 + 4] == 0x0C);
    CHECK(dev.bytes().back() == 0);

    auto t = read_partition_table(dev);
    REQUIRE(t);
    CHECK(t->scheme == PartitionScheme::Mbr);
    REQUIRE(t->partitions.size() == 1);
    CHECK(t->partitions[0].first_lba == 2048);
    CHECK(t->partitions[0].sector_count == p.sector_count);
    CHECK(t->partitions[0].bootable);
    CHECK(t->partitions[0].type_description() == "FAT32");
}

TEST_CASE("GPT: headers, CRCs and backup are valid") {
    test::MemoryDevice dev(64 * MiB);
    LayoutOptions lo;
    lo.scheme = PartitionScheme::Gpt;
    lo.gpt_type = guids::efi_system;
    lo.name = "ESP";
    Partition p = write_single_partition_table(dev, lo);
    const auto& b = dev.bytes();
    const std::uint64_t total = dev.size() / 512;

    // Protective MBR
    CHECK(b[446 + 4] == 0xEE);
    CHECK(le32(&b[446 + 8]) == 1);

    // Primary header
    CHECK(std::memcmp(&b[512], "EFI PART", 8) == 0);
    std::vector<std::uint8_t> hdr(b.begin() + 512, b.begin() + 512 + 92);
    std::uint32_t crc = le32(&hdr[16]);
    put_le32(&hdr[16], 0);
    CHECK(crc32(hdr.data(), 92) == crc);
    CHECK(le64(&b[512 + 32]) == total - 1);  // alternate LBA
    CHECK(crc32(&b[1024], 128 * 128) == le32(&b[512 + 88]));

    // Backup header at the last LBA
    const std::size_t last = static_cast<std::size_t>((total - 1) * 512);
    CHECK(std::memcmp(&b[last], "EFI PART", 8) == 0);
    CHECK(le64(&b[last + 24]) == total - 1);
    CHECK(le64(&b[last + 32]) == 1);

    auto t = read_partition_table(dev);
    REQUIRE(t);
    CHECK(t->scheme == PartitionScheme::Gpt);
    REQUIRE(t->partitions.size() == 1);
    CHECK(t->partitions[0].first_lba == p.first_lba);
    CHECK(t->partitions[0].sector_count == p.sector_count);
    CHECK(t->partitions[0].name == "ESP");
    CHECK(t->partitions[0].type_description() == "EFI System");
}

TEST_CASE("GPT on a 4Kn drive") {
    test::MemoryDevice dev(64 * MiB, 4096);
    LayoutOptions lo;
    lo.scheme = PartitionScheme::Gpt;
    Partition p = write_single_partition_table(dev, lo);
    CHECK(p.first_lba == 256);  // 1 MiB / 4096
    auto t = read_partition_table(dev);
    REQUIRE(t);
    CHECK(t->sector_size == 4096);
    CHECK(t->partitions.at(0).first_lba == 256);
}

TEST_CASE("a corrupted GPT header is not trusted") {
    test::MemoryDevice dev(16 * MiB);
    LayoutOptions lo;
    lo.scheme = PartitionScheme::Gpt;
    write_single_partition_table(dev, lo);
    dev.bytes()[512 + 40] ^= 0xFF;  // flip first-usable-LBA without fixing the CRC
    auto t = read_partition_table(dev);
    // Falls back to the protective MBR view.
    REQUIRE(t);
    CHECK(t->scheme == PartitionScheme::Mbr);
    CHECK(t->partitions.at(0).mbr_type == 0xEE);
}

TEST_CASE("blank media has no partition table") {
    test::MemoryDevice dev(4 * MiB);
    CHECK_FALSE(read_partition_table(dev));
}
