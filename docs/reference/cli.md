# Command-line reference

```text
bootforge [GLOBAL OPTIONS] <command> [OPTIONS] [ARGS]
```

## Global options

| Option | Description |
|---|---|
| `--json` | Machine-readable JSON on stdout (implies `--quiet`) |
| `-q, --quiet` | Only warnings, errors and results |
| `--no-color` | Disable ANSI colours (also honours `NO_COLOR`) |
| `-V, --version` | Print the version and exit |
| `-h, --help` | Help for BootForge or any command |

Options shared by every **destructive** command (`write`, `format`, `check`, `wipe`):

| Option | Description |
|---|---|
| `-y, --yes` | Do not ask for confirmation |
| `--force` | Allow fixed (internal) drives and devices BootForge cannot identify |
| `--unmount` | Unmount the drive's filesystems first (Linux/macOS; automatic on Windows) |

Sizes accept `B`, `K`/`KiB`, `M`/`MiB`, `G`/`GiB`, `T`/`TiB` (binary multiples),
`s` for 512-byte sectors, and decimals: `1.5G`.

---

## list

List drives. **Alias:** `ls`

```text
bootforge list [--all]
```

| Option | Description |
|---|---|
| `-a, --all` | Include fixed, system and virtual drives |

Status column: `ready`, `mounted <paths>`, `read-only`, `system`, `fixed`.

??? example "JSON output"
    ```json
    [
      {
        "path": "/dev/sdb", "name": "sdb", "vendor": "SanDisk", "model": "Ultra Fit",
        "bus": "USB", "size": 30765219840, "sector_size": 512,
        "removable": true, "system": false, "read_only": false,
        "mountpoints": ["/media/me/STICK"]
      }
    ]
    ```

## info

Inspect an image file or a drive without modifying it. **Alias:** `inspect`

```text
bootforge info <path>
```

Reports the image kind, compression, ISO 9660 volume/publisher, El Torito
BIOS/UEFI entries, `/EFI/BOOT` loaders, detected boot loader (GRUB,
ISOLINUX, Windows Boot Manager, systemd-boot), the partition table, and
warnings — e.g. a non-hybrid ISO or a truncated download.

## write

Write an image to a drive, then verify it. **Alias:** `flash`

```text
bootforge write <image> <device> [options]
```

| Option | Default | Description |
|---|---|---|
| `--expect <hex>` | — | Check the image against a published checksum first |
| `--no-verify` | off | Skip the read-back comparison |
| `-b, --block-size` | `4M` | I/O block size |
| `--hash <algo>` | `sha256` | Digest computed while writing (`sha256`, `sha1`, `md5`, `crc32`, `none`) |

`<device>` may also be a file path; it is created if missing. Writing to a
device pads the final partial sector with zeros.

## format

Create a partition table and a FAT32 filesystem.

```text
bootforge format <device> [options]
```

| Option | Default | Description |
|---|---|---|
| `-s, --scheme` | `mbr` | `mbr`, `gpt` or `none` (superfloppy) |
| `-f, --fs` | `fat32` | Filesystem (currently `fat32`) |
| `-l, --label` | `BOOTFORGE` | Volume label, ≤ 11 characters (`""` for none) |
| `-c, --cluster-size` | automatic | Power of two from the sector size to 64 KiB |
| `--esp` | off | Mark as an EFI System Partition |
| `--size` | — | Create/extend an image file of this size |

## check

**Destructive** bad-block and fake-capacity scan. **Alias:** `badblocks`

```text
bootforge check <device> [options]
```

| Option | Default | Description |
|---|---|---|
| `--quick` | off | Sample ~512 blocks instead of the whole drive |
| `-p, --passes` | `1` | 1–4 patterns |
| `-b, --block-size` | `1M` | Test block size |
| `--limit` | — | Test only the first *N* bytes |

Exit status `3` if any defects were found. See [Detect fake drives](../guides/fake-drives.md).

## hash

Checksum files or drives. **Alias:** `sum`

```text
bootforge hash <file>... [-a sha256|sha1|md5|crc32|all] [--expect <hex>]
```

Output matches `sha256sum` (`<algo> <hex>  <file>`). With `--expect`, exits `3`
on a mismatch.

## wipe

Erase partition tables and filesystem signatures.

```text
bootforge wipe <device> [--full]
```

Without `--full`, zeroes the first and last MiB (MBR, GPT + backup, most
superblocks) — instant. `--full` zeroes the entire drive.

## Exit status

| Code | Meaning |
|---|---|
| `0` | Success |
| `1` | Error or declined confirmation |
| `2` | Invalid command line |
| `3` | Verification / checksum mismatch, or defects found |
| `130` | Interrupted (<kbd>Ctrl</kbd>+<kbd>C</kbd>) |

## Environment

| Variable | Effect |
|---|---|
| `NO_COLOR` | Disable colours |
| `FORCE_COLOR` | Force colours even when not writing to a terminal |
| `LANG` / `LC_ALL` | Without a UTF-8 locale, ASCII symbols are used instead of `━ ✔ ▲` |
