# Create a bootable USB drive

BootForge writes images in **raw mode** (a.k.a. *dd mode*): every byte of the
image lands at the same offset on the drive. This is the method recommended by
virtually every Linux distribution, and it is the only way to reproduce disk
images (Raspberry Pi, router firmware, appliance images) exactly.

```mermaid
flowchart LR
    A[Image file<br/>.iso .img .gz .xz .zst] --> B{inspect}
    B -->|ISOHybrid / disk image| C[write<br/>4 MiB blocks]
    B -->|pure ISO| W[/warn: will not boot<br/>from USB/]
    C --> D[sync + drop caches]
    D --> E[verify<br/>byte-by-byte]
    E -->|match| F([✔ Done])
    E -->|mismatch| G([✖ Faulty or fake drive])
```

## Step by step

=== ":fontawesome-brands-linux: Linux"

    ```bash
    bootforge list
    sudo bootforge write debian-12.8.0-amd64-netinst.iso /dev/sdX --unmount
    ```

    !!! tip
        Using `sudo` is the simplest option. Alternatively add yourself to the
        `disk` group — but be aware that it grants raw access to *every* disk.

=== ":fontawesome-brands-apple: macOS"

    ```bash
    bootforge list
    sudo bootforge write debian-12.8.0-amd64-netinst.iso /dev/rdisk4 --unmount
    ```

    The `rdisk` node bypasses the buffer cache and is typically 3–10× faster
    than `disk`. When macOS says *"The disk you inserted was not readable"*
    after writing, click **Ignore** — that is normal for Linux images.

=== ":fontawesome-brands-windows: Windows"

    ```powershell
    bootforge list
    bootforge write debian-12.8.0-amd64-netinst.iso '\\.\PhysicalDrive2'
    ```

    Run from an elevated terminal. BootForge locks and dismounts every volume on
    the target drive for the duration of the write, so Explorer windows showing
    the stick must not have files open.

## Compressed images

Images such as `raspios-bookworm-arm64.img.xz` or `haos_generic-x86-64.img.xz`
can be written directly. BootForge detects the format from the file's magic
bytes (not its extension) and streams it through the decompressor:

```bash
sudo bootforge write 2024-11-19-raspios-bookworm-arm64-lite.img.xz /dev/mmcblk0
```

Progress for compressed images is estimated from how much of the *compressed*
file has been consumed, since the decompressed size is not known up-front.

## Choosing the block size

The default 4 MiB block size is close to optimal for USB flash. Very old or
very slow media sometimes do better with 1 MiB:

```bash
sudo bootforge write image.iso /dev/sdb --block-size 1M
```

## What about Windows installer ISOs?

Microsoft's Windows ISOs are **not** hybrid — `bootforge info` will tell you so:

```text
▲ This ISO has no hybrid MBR/GPT, so a byte-for-byte copy will usually NOT boot from USB.
▲ It looks like a Windows installer: these need file-copy ("ISO mode") writing,
  which BootForge does not support yet.
```

Such media need their files extracted onto a FAT32/NTFS partition (Rufus's
*ISO mode*). This is on the [roadmap](../project/faq.md#roadmap).

## Restoring the stick afterwards

A written ISOHybrid stick often looks "small" or "broken" to your OS because
its partition table describes the ISO, not the whole drive. Reformat it:

```bash
sudo bootforge format /dev/sdb --label USB
```
