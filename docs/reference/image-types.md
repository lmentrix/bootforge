# Image types

`bootforge info` classifies every image into one of these kinds.

| Kind | How it is detected | Bootable from USB with `write`? |
|---|---|---|
| **ISOHybrid** | ISO 9660 primary volume descriptor at sector 16 **and** a valid MBR/GPT at sector 0 | :material-check-circle:{ style="color:#2e9d4a" } Yes — the usual case for Linux distributions |
| **Pure ISO** | ISO 9660 without a partition table | :material-alert:{ style="color:#d9822b" } Usually not (needs file-copy mode) |
| **Disk image** | MBR or GPT, no ISO 9660 | :material-check-circle:{ style="color:#2e9d4a" } Yes — Raspberry Pi, appliances, `dd` backups |
| **Compressed** | gzip / xz / zstd / bzip2 / zip magic bytes | Decompressed on the fly (gz, xz, zst) |
| **Unknown** | none of the above | Written as-is |

## What `info` reads from an ISO

| Field | Source |
|---|---|
| Volume ID, system ID, publisher, application | Primary Volume Descriptor |
| Volume size | PVD *volume space size* × *logical block size* (used to detect truncated downloads) |
| BIOS boot | El Torito boot catalog: bootable default entry for platform `0x00` |
| UEFI boot | El Torito section with platform `0xEF`, or an `/EFI/BOOT` directory |
| EFI loaders | `BOOT*.EFI` files in `/EFI/BOOT` (e.g. `BOOTX64.EFI`, `BOOTAA64.EFI`) |
| Boot loader | `/isolinux`, `/boot/grub`, `/bootmgr`, `/loader/entries` |
| Windows installer | `/sources/install.wim` or `install.esd` |
| Largest file | Bounded walk of the directory tree (FAT32 can't hold files ≥ 4 GiB) |

## Compression formats

| Format | Magic | Library | Build option |
|---|---|---|---|
| gzip (incl. multi-member) | `1F 8B` | zlib | `BOOTFORGE_WITH_ZLIB` |
| xz | `FD 37 7A 58 5A 00` | liblzma | `BOOTFORGE_WITH_LZMA` |
| Zstandard | `28 B5 2F FD` | libzstd | `BOOTFORGE_WITH_ZSTD` |
| bzip2 | `42 5A 68` | — | detected, not supported |
| zip | `50 4B 03 04` | — | detected, not supported |

The format is detected from content, never from the file extension.
