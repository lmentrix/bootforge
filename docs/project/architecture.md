# Architecture

BootForge is split into a reusable **core library** and a thin **CLI**.

```mermaid
flowchart TB
    subgraph CLI["bootforge CLI"]
        direction LR
        main["main.cpp<br/><small>CLI11 parsing</small>"] --> cmds["commands.cpp<br/><small>list · info · write · format<br/>check · hash · wipe</small>"]
        cmds --> safety["safety.cpp<br/><small>target authorisation</small>"]
        cmds --> term["terminal.cpp<br/><small>colours · progress · prompts</small>"]
    end

    subgraph Core["libbootforge"]
        direction LR
        ops["ops/<br/><small>write · verify · badblocks · wipe</small>"]
        image["image/<br/><small>ISO 9660 · El Torito</small>"]
        part["partition/<br/><small>MBR · GPT</small>"]
        fat["fs/<br/><small>FAT32</small>"]
        src["io/<br/><small>raw · gz · xz · zst</small>"]
        hash["hash/<br/><small>SHA-256 · SHA-1 · MD5 · CRC-32</small>"]
        ops --> src
        ops --> hash
        image --> part
    end

    subgraph IO["Storage abstraction"]
        direction LR
        bd[["BlockDevice"]]
        drives[["drives.hpp"]]
    end

    subgraph Platform["platform/ (OS-specific)"]
        direction LR
        posix["posix/<br/><small>pread · pwrite · ioctl</small>"]
        linux["linux/<br/><small>sysfs · mountinfo</small>"]
        mac["macos/<br/><small>DiskArbitration</small>"]
        win["win32/<br/><small>DeviceIoControl</small>"]
    end

    CLI ==> Core
    Core ==> IO
    IO -.-> Platform
```

## Source layout

```text
include/bootforge/      public headers (the library API)
src/
  util/                 sizes, formatting, aligned buffers, randomness
  hash/                 dependency-free digests
  io/                   ImageSource + decompressors
  image/                ISO 9660 / El Torito / hybrid detection
  partition/            MBR & GPT read/write
  fs/                   FAT32 formatter
  ops/                  write, verify, bad-block scan, wipe
  platform/
    posix/              BlockDevice for Linux & macOS
    linux/              drive enumeration via /sys/block, /proc/self/mountinfo
    macos/              drive enumeration via DiskArbitration
    win32/              BlockDevice + enumeration via DeviceIoControl
  cli/                  the bootforge executable
tests/                  doctest unit tests + cli_test.sh end-to-end tests
examples/               small programs using the library
docs/                   this site (MkDocs Material)
```

## Design decisions

**One I/O abstraction.**
`BlockDevice` hides `pread`/`pwrite`, `ReadFile`/`WriteFile`, `BLKGETSIZE64`,
`DKIOCGETBLOCKCOUNT` and `IOCTL_DISK_GET_LENGTH_INFO`. Image files and drives
are interchangeable — the CLI can format a `.img` exactly like `/dev/sdb`, and
tests use in-memory devices, including deliberately broken ones.

**Streaming everything.**
Images are never loaded or decompressed to disk. A write is a loop of
*read block → hash → write block*, with 4 MiB sector-aligned buffers suitable
for `O_DIRECT`/`FILE_FLAG_NO_BUFFERING`.

**Verification that means something.**
After `sync`, BootForge drops the OS's cached copy of the device before
reading it back; otherwise the verify pass would just compare RAM with RAM.
The comparison is byte-by-byte against a re-opened image stream, so it also
works for compressed images and reports the exact offset of the first
mismatch.

**Platform code at the edges.**
Only `src/platform/*` includes OS headers. Each platform provides exactly
two things: `BlockDevice::open` and the `drives.hpp` functions.

**Own implementations where it matters.**
Hashes, the partition writer and the FAT32 formatter are implemented in-tree,
so their behaviour is identical everywhere and fully covered by tests.
Third-party libraries are used for things that are hard to get right and not
core to the domain: argument parsing (CLI11), formatting ({fmt}), JSON and
decompression.

## Writing data, step by step

```mermaid
sequenceDiagram
    participant U as User
    participant C as CLI
    participant S as Safety
    participant W as write_image
    participant D as BlockDevice
    U->>C: bootforge write img /dev/sdb
    C->>C: inspect_image(img)
    C->>S: authorize_target(/dev/sdb)
    S->>S: find_drive — system? removable? mounted?
    S->>U: "Type yes to continue"
    U-->>S: yes
    S->>S: unmount_drive (if --unmount)
    C->>D: open(write, exclusive)
    C->>W: write_image(img, dev)
    loop every 4 MiB
        W->>W: read & hash block
        W->>D: write_at(offset, block)
    end
    W->>D: sync() + drop_caches()
    loop every 4 MiB
        W->>D: read_at(offset)
        W->>W: compare with image
    end
    W-->>C: WriteResult (bytes, digest, verified)
    C->>D: reread_partitions()
```

## Testing

* **Unit tests** (doctest): hash test vectors, MBR/GPT round-trips and CRCs,
  FAT32 layout invariants for sizes from 64 MiB to 1 TiB, a synthetic El Torito
  ISO, write/verify against in-memory, lying, fake-capacity and faulty devices.
* **End-to-end tests** (`tests/cli_test.sh`): drive the real binary against
  image files and validate the results with independent tools — `fsck.fat`,
  `sgdisk -v`, `sha256sum`, `xorriso`, `gzip`/`xz`/`zstd`.
* **CI** builds on Linux (GCC & Clang, warnings as errors), macOS, Windows
  (MSVC and MinGW), and runs the suite under AddressSanitizer +
  UndefinedBehaviorSanitizer.
