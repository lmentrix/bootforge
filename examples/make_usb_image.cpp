// Creates a 256 MiB GPT disk image with a FAT32 EFI System Partition.
#include <bootforge/bootforge.hpp>

#include <cstdio>

int main(int argc, char** argv) {
    const char* path = argc > 1 ? argv[1] : "esp.img";
    try {
        bf::OpenOptions open;
        open.write = open.create = true;
        open.create_size = 256 * bf::MiB;
        auto disk = bf::BlockDevice::open(path, open);

        bf::LayoutOptions layout;
        layout.scheme = bf::PartitionScheme::Gpt;
        layout.gpt_type = bf::guids::efi_system;
        layout.name = "EFI System";
        bf::Partition part = bf::write_single_partition_table(*disk, layout);

        bf::Fat32Options fat;
        fat.label = "EFI";
        const std::uint64_t ss = disk->sector_size();
        bf::Fat32Layout L = bf::format_fat32(*disk, part.first_lba * ss, part.sector_count * ss, fat);

        std::printf("%s: GPT, partition at LBA %llu, FAT32 with %u clusters of %u bytes\n", path,
                    static_cast<unsigned long long>(part.first_lba), L.cluster_count, L.cluster_bytes());
        return 0;
    } catch (const bf::Error& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
}
