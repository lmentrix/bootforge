# Safety model

Writing to the wrong disk is the one mistake a tool like this must make
(nearly) impossible. BootForge stacks several independent checks.

## The checks, in order

| # | Check | Can it be overridden? |
|---|---|---|
| 1 | Target must exist; device paths that don't resolve are rejected | — |
| 2 | **System drive** — holds `/`, `/boot`, `/usr`, `/home`, swap, the Windows directory, or is the macOS boot disk | **Never** |
| 3 | **Read-only** drive (write-protect switch) | Never |
| 4 | **Fixed / internal** drive (not removable, not USB/SD) | `--force` |
| 5 | Device BootForge cannot identify as a whole drive (e.g. a partition) | `--force` |
| 6 | Typed confirmation: `yes` | `--yes` |
| 7 | **Mounted** filesystems | `--unmount` (Linux/macOS); automatic lock + dismount on Windows |
| 8 | Exclusive open (`O_EXCL` on Linux) fails if anything still uses the drive | — |

Additional rules:

* Without a terminal, destructive commands refuse to run unless `--yes` is given.
* Image files that are new or empty need no confirmation; non-empty files do.
* `--expect` checksum and label validation happen **before** the target is touched.
* The confirmation summary always shows path, model, size, bus and mount points.

## How "system drive" is determined

=== "Linux"

    Every partition of the disk — and every *holder* of those partitions
    (LVM, LUKS, RAID via `/sys/block/*/holders`) — is matched against
    `/proc/self/mountinfo` and `/proc/swaps`. A mount on `/`, `/boot`,
    `/boot/efi`, `/efi`, `/usr`, `/var`, `/home`, `/nix`, `/opt` or `/srv`, or any
    active swap, marks the disk as a system disk.

=== "macOS"

    DiskArbitration's `DeviceInternal` / `MediaRemovable` / protocol keys, plus
    `getmntinfo()` to find a slice mounted on `/`.

=== "Windows"

    The volume containing `GetSystemWindowsDirectory()` is resolved with
    `IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS` to the physical drive(s) it spans.

## Interrupting

<kbd>Ctrl</kbd>+<kbd>C</kbd> requests a clean stop at the next block
boundary; the drive is left partially written and BootForge says so. Press it a
second time to exit immediately.

## Reporting a safety issue

If you find a way to make BootForge write to a disk it should have refused,
please open an issue labelled **safety** — these are treated as the highest
priority bugs.
