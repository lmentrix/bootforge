<div align="center">

<img src="docs/assets/logo.svg" width="110" alt="BootForge logo">

# BootForge

**Create bootable USB drives, format flash media and unmask fake-capacity sticks —<br>
from one fast, safe, dependency-light C++ tool for Linux, macOS and Windows.**

[![CI](https://github.com/lmentrix/bootforge/actions/workflows/ci.yml/badge.svg)](https://github.com/lmentrix/bootforge/actions/workflows/ci.yml)
[![Docs](https://github.com/lmentrix/bootforge/actions/workflows/docs.yml/badge.svg)](https://lmentrix.github.io/bootforge/)
[![License: MIT](https://img.shields.io/badge/license-MIT-orange.svg)](LICENSE)
![C++17](https://img.shields.io/badge/C%2B%2B-17-blue.svg?logo=cplusplus)
![Platforms](https://img.shields.io/badge/platforms-Linux%20%7C%20macOS%20%7C%20Windows-lightgrey.svg)

[**Documentation**](https://lmentrix.github.io/bootforge/) ·
[Quick start](https://lmentrix.github.io/bootforge/getting-started/quickstart/) ·
[CLI reference](https://lmentrix.github.io/bootforge/reference/cli/) ·
[Library API](https://lmentrix.github.io/bootforge/reference/library/)

</div>

---

```console
$ sudo bootforge write ubuntu-24.04-desktop-amd64.iso /dev/sdb
◆ BootForge v0.1.0

  Image          ubuntu-24.04-desktop-amd64.iso
  Type           ISOHybrid (ISO 9660 + disk partition table)
  Target         /dev/sdb
  Drive          SanDisk Ultra Fit
  Size           28.7 GiB · USB · removable

⚠ BootForge will ERASE ALL DATA on /dev/sdb. Type yes to continue: yes
  Write    ━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━ 100.0%  5.69 GiB / 5.69 GiB  41.3 MiB/s  2m 21s
  Verify   ━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━ 100.0%  5.69 GiB / 5.69 GiB  112 MiB/s   52s

✔ Wrote 5.69 GiB in 2m 21s (41.3 MiB/s)
✔ Verified — every byte matches the image (52s)
✔ Done. It is now safe to remove the drive.
```

## ✨ Features

|   |   |
|---|---|
| 🔥 **Bootable USB in one command** | Writes ISOHybrid ISOs and raw disk images byte-for-byte, then re-reads the drive to *prove* the copy is perfect. |
| 🗜️ **Compressed images, streamed** | `.gz`, `.xz` and `.zst` are decompressed on the fly — no temp files. |
| 🔍 **Image inspector** | ISO volume, El Torito BIOS/UEFI entries, EFI loaders, boot loader, partition table, truncated-download detection. |
| 🧱 **Partition & format** | Aligned MBR, GPT or superfloppy + a spec-compliant FAT32 that passes `fsck.fat` and `sgdisk -v`. |
| 🕵️ **Fake-drive detector** | Per-block signatures catch counterfeit sticks that wrap writes, and estimate their real capacity. |
| ✅ **Checksums** | SHA-256 / SHA-1 / MD5 / CRC-32; `--expect` verifies a download before writing. |
| 🛡️ **Hard to misuse** | Never touches your system disk; refuses fixed and mounted drives by default; always confirms. |
| 🤖 **Scriptable** | `--json` output for every command, stable exit codes, CI-friendly progress. |
| 📚 **A library, not just a tool** | All logic lives in `libbootforge`, a small C++17 library you can embed. |

## 🚀 Quick start

```bash
bootforge list                                   # find your USB drive
bootforge info distro.iso                        # is it bootable? BIOS? UEFI?
sudo bootforge write distro.iso /dev/sdb         # write + verify
sudo bootforge format /dev/sdb --label DATA      # back to a normal FAT32 stick
sudo bootforge check /dev/sdb --quick            # is this bargain stick a fake?
```

| Command | Description |
|---|---|
| `list` | Removable drives with size, bus, model and mount status |
| `info` | Inspect an image or drive |
| `write` | Write an image (raw/dd mode), verify it, print its SHA-256 |
| `format` | MBR / GPT / superfloppy + FAT32, optional EFI System Partition |
| `check` | Destructive bad-block and fake-capacity scan |
| `hash` | Checksums of files or drives |
| `wipe` | Erase partition tables and signatures |

Drive names: `/dev/sdX` on Linux, `/dev/diskN` (or faster `/dev/rdiskN`) on macOS,
`\\.\PhysicalDriveN` on Windows (elevated terminal).

## 📦 Installation

Grab a static binary from the [releases page](https://github.com/lmentrix/bootforge/releases), or build from source:

```bash
git clone https://github.com/lmentrix/bootforge.git && cd bootforge
cmake --preset release
cmake --build --preset release
ctest --preset release
sudo cmake --install build/release
```

Requires a C++17 compiler, CMake ≥ 3.21 and git. Dependencies are fetched
automatically; install `zlib`, `liblzma` and `libzstd` development packages
for `.gz`, `.xz` and `.zst` support. See the
[installation guide](https://lmentrix.github.io/bootforge/getting-started/installation/)
for per-platform instructions and build options.

## 🧩 Use it as a library

```cpp
#include <bootforge/bootforge.hpp>

bf::OpenOptions open;
open.write = true;
auto drive = bf::BlockDevice::open("/dev/sdb", open);

bf::WriteResult r = bf::write_image("distro.iso.xz", *drive, {}, [](const bf::Progress& p) {
    std::printf("\r%s %5.1f%%", p.phase.c_str(), p.fraction * 100);
});
// r.verified == true, r.digest == "<sha256 of the image data>"
```

```cmake
FetchContent_Declare(bootforge GIT_REPOSITORY https://github.com/lmentrix/bootforge.git GIT_TAG v0.1.0)
set(BOOTFORGE_BUILD_CLI OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(bootforge)
target_link_libraries(my_app PRIVATE bootforge::core)
```

## 🏗️ Built with

| | |
|---|---|
| [CLI11](https://github.com/CLIUtils/CLI11) | command-line parsing |
| [{fmt}](https://github.com/fmtlib/fmt) | formatting |
| [nlohmann/json](https://github.com/nlohmann/json) | `--json` output |
| [zlib](https://zlib.net) · [liblzma](https://tukaani.org/xz/) · [zstd](https://github.com/facebook/zstd) | decompression |
| [doctest](https://github.com/doctest/doctest) | unit tests |
| [MkDocs Material](https://squidfunk.github.io/mkdocs-material/) | documentation |

Hashing, MBR/GPT and FAT32 are implemented in-tree and covered by tests that
validate the output with `fsck.fat`, `sgdisk`, `sha256sum` and `xorriso`.

## 🗺️ Roadmap

- [ ] ISO file-copy mode for non-hybrid ISOs (Windows installers)
- [ ] exFAT and NTFS formatting
- [ ] Persistent storage for live Linux images
- [ ] Graphical front end

## 🤝 Contributing

Contributions are welcome — see [CONTRIBUTING.md](CONTRIBUTING.md).

## 📄 License

[MIT](LICENSE). BootForge is an independent project inspired by
[Rufus](https://rufus.ie); it is not affiliated with or endorsed by the Rufus project.
