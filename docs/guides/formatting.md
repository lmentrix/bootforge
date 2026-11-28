# Format a drive

`bootforge format` creates a fresh partition table holding one partition that
spans the whole drive, then formats it as **FAT32** — the one filesystem every
OS, firmware, TV, car stereo and 3D printer can read.

```bash
sudo bootforge format /dev/sdb --label PHOTOS
```

## Partition schemes

| `--scheme` | Layout | Use when |
|---|---|---|
| `mbr` *(default)* | MBR, one primary partition type `0x0C` (FAT32 LBA), active flag set | Maximum compatibility with old BIOSes and devices |
| `gpt` | Protective MBR + GPT (primary and backup), "Microsoft basic data" type | UEFI-only machines, drives > 2 TiB |
| `none` | No table — the filesystem starts at sector 0 ("superfloppy") | Some embedded devices, cameras |

Partitions start at **1 MiB** and (for MBR and GPT) are sized to a multiple of
1 MiB, matching the erase-block geometry of flash media. Before writing the
new table BootForge zeroes the first and the last MiB of the drive, so stale
GPT backups or filesystem signatures cannot confuse the OS later.

### EFI System Partition

```bash
sudo bootforge format /dev/sdb --scheme gpt --esp --label EFI
```

`--esp` sets the partition type to *EFI System* (`C12A7328-F81F-11D2-BA4B-00A0C93EC93B`
on GPT, `0xEF` on MBR). Copy a `\EFI\BOOT\BOOTX64.EFI` onto it and UEFI
firmware will boot it directly.

## FAT32 details

| Setting | Value |
|---|---|
| Reserved sectors | 32, padded so the data region is **cluster-aligned** |
| FAT copies | 2 |
| Root directory | cluster 2 |
| FSInfo / backup boot sector | sectors 1 / 6 |
| Boot code | prints *"not bootable"* and halts instead of hanging |
| Volume ID | random |

The default cluster size follows Microsoft's table:

| Volume size | Cluster size |
|---|---|
| ≤ 260 MiB | 512 B |
| ≤ 8 GiB | 4 KiB |
| ≤ 16 GiB | 8 KiB |
| ≤ 32 GiB | 16 KiB |
| > 32 GiB | 32 KiB |

Override with `--cluster-size 64K` (larger clusters = fewer FAT updates and
faster large-file writes, at the cost of slack space for small files).

!!! note "Limits"
    FAT32 needs at least 65 525 clusters (≈ 33 MiB with 512-byte clusters) and
    files cannot exceed 4 GiB − 1 byte. exFAT and NTFS support are on the
    roadmap.

## Creating image files

The target can be a plain file. `--size` creates (or extends) it:

```bash
bootforge format sdcard.img --size 512M --scheme gpt --label BOOT
```

Image files are handy for testing, for VMs and for preparing media in CI
without any special privileges.

## Labels

Labels are up to 11 characters, upper-cased, and may not contain
`" * + , . / : ; < = > ? [ \ ] |`. They are validated **before** anything is
written.
