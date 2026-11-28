# C++ library API

Everything the CLI does is implemented in **`libbootforge`** (CMake target
`bootforge::core`), a C++17 static library with no mandatory runtime
dependencies. The CLI is a thin layer of argument parsing and presentation on
top of it.

## Adding it to your project

```cmake title="CMakeLists.txt"
include(FetchContent)
FetchContent_Declare(bootforge
    GIT_REPOSITORY https://github.com/lmentrix/bootforge.git
    GIT_TAG        v0.1.0)
set(BOOTFORGE_BUILD_CLI OFF CACHE BOOL "" FORCE)  # library only
FetchContent_MakeAvailable(bootforge)

target_link_libraries(my_app PRIVATE bootforge::core)
```

```cpp
#include <bootforge/bootforge.hpp>   // umbrella header, namespace bf
```

Tests and examples are only built when BootForge is the top-level project.

## Concepts

```mermaid
classDiagram
    class BlockDevice {
        <<interface>>
        +open(path, OpenOptions)$ unique_ptr~BlockDevice~
        +size() uint64
        +sector_size() uint32
        +is_device() bool
        +read_at(offset, buf, n)
        +write_at(offset, buf, n)
        +sync()
        +drop_caches()
        +reread_partitions()
    }
    class ImageSource {
        <<interface>>
        +open(path)$ unique_ptr~ImageSource~
        +read(buf, n) size_t
        +size() optional~uint64~
        +compression() Compression
    }
    BlockDevice <|.. PosixDevice
    BlockDevice <|.. Win32Device
    ImageSource <|.. RawSource
    ImageSource <|.. GzipSource
    ImageSource <|.. XzSource
    ImageSource <|.. ZstdSource
    ImageSource --> BlockDevice : reads via
```

* **`BlockDevice`** — random-access storage: a whole drive, a partition or a
  plain file. All I/O in the library goes through it, which keeps platform
  code in one place and makes testing with in-memory fakes trivial.
* **`ImageSource`** — a sequential, possibly decompressing, byte stream.
* **Operations** (`write_image`, `check_bad_blocks`, `wipe_device`,
  `write_single_partition_table`, `format_fat32`) are free functions that take
  a `BlockDevice&` plus an options struct and an optional progress callback.

## Examples

These programs live in [`examples/`](https://github.com/lmentrix/bootforge/tree/main/examples)
and are compiled by CI.

### Flash an image

```cpp title="examples/flash.cpp"
--8<-- "examples/flash.cpp"
```

### Build a UEFI boot disk image

```cpp title="examples/make_usb_image.cpp"
--8<-- "examples/make_usb_image.cpp"
```

### List drives

```cpp title="examples/list_drives.cpp"
--8<-- "examples/list_drives.cpp"
```

## API summary

### Drives — `<bootforge/drives.hpp>`

| | |
|---|---|
| `std::vector<DriveInfo> list_drives(bool include_all = false)` | Removable drives (or all) |
| `std::optional<DriveInfo> find_drive(const std::string& path)` | Whole-drive lookup; `nullopt` for files/partitions |
| `void unmount_drive(const DriveInfo&)` | Unmount every filesystem on the drive |
| `DriveInfo::is_candidate()` | Removable, not system, not read-only |

### Images — `<bootforge/image.hpp>`, `<bootforge/image_source.hpp>`

| | |
|---|---|
| `ImageInfo inspect_image(const std::string& path)` | Kind, ISO details, partition table, notes & warnings |
| `ImageInfo inspect_image(BlockDevice&)` | Same, on an open device |
| `Compression detect_compression(path)` | From magic bytes |
| `bool compression_supported(Compression)` | Whether this build can decompress it |
| `ImageSource::open(path)` | Transparent decompression |

### Operations — `<bootforge/operations.hpp>`

| | |
|---|---|
| `WriteResult write_image(image, dev, WriteOptions, ProgressCallback)` | Write + verify |
| `BadBlockReport check_bad_blocks(dev, BadBlockOptions, ProgressCallback)` | Destructive surface scan |
| `void wipe_device(dev, bool full, ProgressCallback, const std::atomic<bool>* cancel)` | Erase signatures |

All long-running operations accept `const std::atomic<bool>* cancel`; setting
it makes the operation throw `bf::Cancelled` at the next block boundary.

### Partitions & filesystems — `<bootforge/partition.hpp>`, `<bootforge/fat32.hpp>`

| | |
|---|---|
| `std::optional<PartitionTable> read_partition_table(dev)` | MBR or GPT (CRC-checked) |
| `Partition write_single_partition_table(dev, LayoutOptions)` | Fresh aligned MBR/GPT |
| `Fat32Layout plan_fat32(bytes, sector_size, cluster_size)` | Dry-run layout computation |
| `Fat32Layout format_fat32(dev, offset, size, Fat32Options, progress)` | Create FAT32 |

### Hashing — `<bootforge/hash.hpp>`

```cpp
auto h = bf::make_hasher("sha256");   // "sha1", "md5", "crc32"
h->update(data, size);
std::string hex = h->finish_hex();

std::uint32_t c = bf::crc32(data, size);
```

### Errors — `<bootforge/error.hpp>`

| Exception | When |
|---|---|
| `bf::Error` | Base class of everything below; also invalid arguments |
| `bf::SystemError` | An OS call failed — `code()` is `errno` / `GetLastError()` |
| `bf::VerifyError` | Read-back mismatch — `offset()` is the first differing byte |
| `bf::Cancelled` | The cancel flag was set |

## Testing your code

Implement `BlockDevice` over a `std::vector` to test without hardware — the
BootForge test suite does exactly that, including fake drives that wrap
addresses and drives with unreadable regions
([`tests/support.hpp`](https://github.com/lmentrix/bootforge/blob/main/tests/support.hpp)).
