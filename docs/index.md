---
title: BootForge
hide:
  - navigation
  - toc
---

<div class="bf-hero" markdown>

![BootForge logo](assets/logo.svg)

# BootForge

<p class="tagline">Create bootable USB drives, format flash media and unmask fake-capacity sticks —
from one fast, safe, dependency-light C++ tool that runs on Linux, macOS and Windows.</p>

[Get started :material-rocket-launch:](getting-started/index.md){ .md-button .md-button--primary }
[CLI reference :material-console:](reference/cli.md){ .md-button }
[View on GitHub :fontawesome-brands-github:](https://github.com/lmentrix/bootforge){ .md-button }

</div>

<div class="bf-terminal" markdown>

```text
$ sudo bootforge write ubuntu-24.04-desktop-amd64.iso /dev/sdb
◆ BootForge v0.1.0

  Image          ubuntu-24.04-desktop-amd64.iso
  Size           5.69 GiB
  Type           ISOHybrid (ISO 9660 + disk partition table)
  Volume         Ubuntu 24.04 LTS amd64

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

</div>

## Why BootForge?

<div class="grid cards" markdown>

-   :material-usb-flash-drive:{ .lg .middle } __Bootable USB in one command__

    ---

    Writes ISOHybrid ISOs and raw disk images byte-for-byte, then re-reads the
    whole drive to **prove** the copy is perfect.

    [:octicons-arrow-right-24: Create a bootable USB](guides/bootable-usb.md)

-   :material-zip-box:{ .lg .middle } __Compressed images, streamed__

    ---

    `.gz`, `.xz` and `.zst` images are decompressed on the fly — no temporary
    files, no doubling of disk usage.

    [:octicons-arrow-right-24: Image types](reference/image-types.md)

-   :material-shield-check:{ .lg .middle } __Hard to misuse__

    ---

    Refuses system disks, fixed drives and mounted volumes by default, and
    always asks before destroying data.

    [:octicons-arrow-right-24: Safety model](project/safety.md)

-   :material-magnify-scan:{ .lg .middle } __Fake-drive detector__

    ---

    A surface scan with per-block signatures catches counterfeit sticks that
    silently wrap writes — and estimates their real size.

    [:octicons-arrow-right-24: Detect fake drives](guides/fake-drives.md)

-   :material-harddisk:{ .lg .middle } __Partition & format__

    ---

    Lays down an aligned MBR or GPT and a spec-compliant FAT32 filesystem that
    passes `fsck.fat` and `sgdisk -v`.

    [:octicons-arrow-right-24: Format a drive](guides/formatting.md)

-   :material-code-braces:{ .lg .middle } __A library, not just a tool__

    ---

    Everything lives in `libbootforge`, a small C++17 library you can embed in
    your own GUI, installer or test rig.

    [:octicons-arrow-right-24: Library API](reference/library.md)

</div>

## At a glance

| Command | What it does |
|---|---|
| [`bootforge list`](reference/cli.md#list) | Show removable drives, their size, bus and mount status |
| [`bootforge info`](reference/cli.md#info) | Inspect an image: ISO volume, BIOS/UEFI boot support, partitions |
| [`bootforge write`](reference/cli.md#write) | Write an image to a drive and verify it |
| [`bootforge format`](reference/cli.md#format) | Create an MBR/GPT partition table and a FAT32 filesystem |
| [`bootforge check`](reference/cli.md#check) | Bad-block & fake-capacity scan (destructive) |
| [`bootforge hash`](reference/cli.md#hash) | SHA-256 / SHA-1 / MD5 / CRC-32 of files or drives |
| [`bootforge wipe`](reference/cli.md#wipe) | Erase partition tables and signatures |

!!! tip "Inspired by Rufus"
    BootForge is an independent project inspired by the much-loved
    [Rufus](https://rufus.ie) utility for Windows. It focuses on a scriptable,
    cross-platform command line and a reusable C++ core. It is not affiliated
    with Rufus.
