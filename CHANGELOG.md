# Changelog

All notable changes to this project are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
[Semantic Versioning](https://semver.org/).

## [Unreleased]

## [0.1.0] - 2026-11-28

### Added

- `write`: raw (dd-mode) image writing with byte-for-byte read-back verification,
  on-the-fly gzip / xz / zstd decompression, SHA-256 of the written data and
  `--expect` checksum verification before writing.
- `info`: ISO 9660 / El Torito inspection (volume, BIOS & UEFI entries, EFI
  loaders, boot loader, Windows-installer detection), MBR/GPT parsing, warnings
  for non-hybrid ISOs and truncated downloads.
- `format`: aligned MBR, GPT or superfloppy layouts with a spec-compliant
  FAT32 filesystem; EFI System Partition support; image-file creation.
- `check`: destructive bad-block scan with per-block signatures that detects
  fake-capacity drives and estimates their real size; `--quick` sampling mode.
- `hash`: SHA-256, SHA-1, MD5 and CRC-32 in a single pass.
- `wipe`: erase partition tables and signatures, or the whole drive.
- `list`: removable-drive discovery on Linux (sysfs), macOS (DiskArbitration)
  and Windows (IOCTL_STORAGE_QUERY_PROPERTY), with system-disk detection.
- Safety guard rails: system-disk refusal, removable-only by default, typed
  confirmation, mount detection, exclusive opens and Windows volume locking.
- `--json` output for every command; documented exit codes.
- `libbootforge` C++17 library with examples.
