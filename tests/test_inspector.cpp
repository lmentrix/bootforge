#include "support.hpp"

#include <doctest/doctest.h>

using namespace bf;

namespace {

constexpr std::size_t S = 2048;

/// Appends an ISO 9660 directory record.
void dir_record(std::vector<std::uint8_t>& out, const std::string& name, std::uint32_t extent,
                std::uint32_t length, bool dir) {
    std::size_t len = 33 + name.size();
    if (len % 2) ++len;
    std::vector<std::uint8_t> r(len, 0);
    r[0] = static_cast<std::uint8_t>(len);
    put_le32(&r[2], extent);
    put_le32(&r[10], length);
    r[25] = dir ? 0x02 : 0x00;
    r[32] = static_cast<std::uint8_t>(name.size());
    std::memcpy(&r[33], name.data(), name.size());
    out.insert(out.end(), r.begin(), r.end());
}

void directory(test::MemoryDevice& dev, std::uint32_t lba, std::uint32_t parent,
               const std::vector<std::tuple<std::string, std::uint32_t, std::uint32_t, bool>>& entries) {
    std::vector<std::uint8_t> d;
    dir_record(d, std::string(1, '\0'), lba, S, true);
    dir_record(d, std::string(1, '\1'), parent, S, true);
    for (const auto& [n, e, l, isdir] : entries) dir_record(d, n, e, l, isdir);
    std::memcpy(&dev.bytes()[lba * S], d.data(), d.size());
}

/// Builds a small El Torito ISO: BIOS + UEFI entries, /EFI/BOOT/BOOTX64.EFI.
void build_iso(test::MemoryDevice& dev, bool hybrid) {
    auto& b = dev.bytes();
    std::uint8_t* pvd = &b[16 * S];
    pvd[0] = 1;
    std::memcpy(pvd + 1, "CD001", 5);
    pvd[6] = 1;
    std::memset(pvd + 40, ' ', 32);
    std::memcpy(pvd + 40, "TEST_LIVE_2026", 14);
    put_le32(pvd + 80, static_cast<std::uint32_t>(dev.size() / S));
    put_le16(pvd + 128, S);
    std::uint8_t* root = pvd + 156;
    root[0] = 34;
    put_le32(root + 2, 20);
    put_le32(root + 10, S);
    root[25] = 0x02;
    root[32] = 1;

    std::uint8_t* br = &b[17 * S];
    br[0] = 0;
    std::memcpy(br + 1, "CD001", 5);
    br[6] = 1;
    std::memcpy(br + 7, "EL TORITO SPECIFICATION", 23);
    put_le32(br + 71, 19);

    std::uint8_t* term = &b[18 * S];
    term[0] = 255;
    std::memcpy(term + 1, "CD001", 5);

    std::uint8_t* cat = &b[19 * S];
    cat[0] = 0x01;          // validation entry, platform x86
    cat[30] = 0x55;
    cat[31] = 0xAA;
    cat[32] = 0x88;         // default entry: bootable
    cat[64] = 0x91;         // final section header
    cat[65] = 0xEF;         // EFI
    put_le16(cat + 66, 1);
    cat[96] = 0x88;

    directory(dev, 20, 20, {{"EFI", 21, S, true}, {"README.TXT;1", 24, 5000, false}});
    directory(dev, 21, 20, {{"BOOT", 22, S, true}});
    directory(dev, 22, 21, {{"BOOTX64.EFI;1", 23, 100, false}, {"GRUBX64.EFI;1", 23, 100, false}});

    if (hybrid) {
        b[446] = 0x80;
        b[446 + 4] = 0x17;
        put_le32(&b[446 + 8], 0);
        put_le32(&b[446 + 12], static_cast<std::uint32_t>(dev.size() / 512));
        b[510] = 0x55;
        b[511] = 0xAA;
    }
}

} // namespace

TEST_CASE("El Torito ISO: volume, BIOS/UEFI entries and EFI loaders") {
    test::MemoryDevice dev(64 * S);
    build_iso(dev, false);
    ImageInfo im = inspect_image(dev);
    CHECK(im.kind == ImageKind::Iso);
    REQUIRE(im.iso);
    CHECK(im.iso->volume_id == "TEST_LIVE_2026");
    CHECK(im.iso->el_torito);
    CHECK(im.iso->bios_bootable);
    CHECK(im.iso->uefi_bootable);
    CHECK(im.iso->has_efi_directory);
    CHECK(im.iso->efi_loaders == std::vector<std::string>{"BOOTX64.EFI"});
    CHECK(im.iso->largest_file == 5000);
    CHECK_FALSE(im.warnings.empty());  // not hybrid: warn that dd mode will not boot
}

TEST_CASE("ISOHybrid: ISO 9660 plus an MBR") {
    test::MemoryDevice dev(64 * S);
    build_iso(dev, true);
    ImageInfo im = inspect_image(dev);
    CHECK(im.kind == ImageKind::IsoHybrid);
    REQUIRE(im.partition_table);
    CHECK(im.partition_table->partitions.size() == 1);
    CHECK(im.warnings.empty());
}

TEST_CASE("raw disk image with a GPT") {
    test::MemoryDevice dev(16 * MiB);
    LayoutOptions lo;
    lo.scheme = PartitionScheme::Gpt;
    write_single_partition_table(dev, lo);
    ImageInfo im = inspect_image(dev);
    CHECK(im.kind == ImageKind::DiskImage);
    CHECK_FALSE(im.iso);
}

TEST_CASE("compressed images are recognised by magic bytes") {
    const std::uint8_t gz[] = {0x1F, 0x8B, 0x08, 0};
    const std::uint8_t xz[] = {0xFD, '7', 'z', 'X', 'Z', 0};
    const std::uint8_t zst[] = {0x28, 0xB5, 0x2F, 0xFD};
    const std::uint8_t zip[] = {'P', 'K', 3, 4};
    CHECK(detect_compression(gz, sizeof gz) == Compression::Gzip);
    CHECK(detect_compression(xz, sizeof xz) == Compression::Xz);
    CHECK(detect_compression(zst, sizeof zst) == Compression::Zstd);
    CHECK(detect_compression(zip, sizeof zip) == Compression::Zip);
    CHECK(detect_compression(zip, 2) == Compression::None);

    test::MemoryDevice dev(4096);
    std::memcpy(dev.bytes().data(), gz, sizeof gz);
    CHECK(inspect_image(dev).kind == ImageKind::Compressed);
}

TEST_CASE("unrecognised data is reported as unknown, not rejected") {
    test::MemoryDevice dev(1 * MiB);
    auto data = test::random_data(dev.bytes().size());
    data[510] = data[511] = 0;
    dev.bytes() = data;
    ImageInfo im = inspect_image(dev);
    CHECK(im.kind == ImageKind::Unknown);
}
