# Quick start

This walk-through turns a Linux ISO into a bootable USB stick.

## 1. Find your drive

Plug in the USB stick and list removable drives:

```console
$ bootforge list
  DEVICE          SIZE  BUS      MODEL                 STATUS
  /dev/sdb    28.7 GiB  USB      SanDisk Ultra Fit     mounted /media/me/STICK
  /dev/sdc    14.9 GiB  USB      Kingston DataTraveler ready
```

!!! info "Device names per platform"
    | Platform | Looks like | Notes |
    |---|---|---|
    | Linux | `/dev/sdb`, `/dev/mmcblk0` | Always the whole disk — not `/dev/sdb1` |
    | macOS | `/dev/disk4` | `/dev/rdisk4` (raw node) is noticeably faster |
    | Windows | `\\.\PhysicalDrive2` | Quote it in PowerShell: `'\\.\PhysicalDrive2'` |

Internal and system drives are hidden unless you pass `--all`, and BootForge
will refuse to write to the drive your OS runs from no matter what.

## 2. Check the image (optional, recommended)

```console
$ bootforge info ubuntu-24.04-desktop-amd64.iso
  File           ubuntu-24.04-desktop-amd64.iso
  Size           5.69 GiB
  Type           ISOHybrid (ISO 9660 + disk partition table)
  Volume         Ubuntu 24.04 LTS amd64
  Bootloader     GRUB
  BIOS boot      ✔ yes
  UEFI boot      ✔ yes  (BOOTX64.EFI)

✔ ISOHybrid image: writing it byte-for-byte (dd mode) produces a bootable USB drive
```

## 3. Write it

```console
$ sudo bootforge write ubuntu-24.04-desktop-amd64.iso /dev/sdb --unmount \
      --expect <sha256-from-SHA256SUMS>
```

* `--expect` verifies the download against the published SHA-256 **before** anything is written.
* `--unmount` unmounts the stick's auto-mounted partitions (Windows does this automatically).
* After writing, BootForge re-reads the drive and compares every byte. Use `--no-verify` to skip that.

## 4. Boot it

Eject the drive, plug it into the target machine and pick it from the firmware
boot menu (often <kbd>F12</kbd>, <kbd>F10</kbd>, <kbd>Esc</kbd> or hold <kbd>Option</kbd> on a Mac).

## What next?

* Turn the stick back into a normal storage drive: `bootforge format /dev/sdb --label DATA`
* Suspicious bargain stick? `bootforge check /dev/sdb --quick`
* Automate it: every command supports `--json` — see [Scripting](../guides/scripting.md).
