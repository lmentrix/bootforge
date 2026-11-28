# Installation

## Prebuilt binaries

Every [release](https://github.com/lmentrix/bootforge/releases) ships static
binaries for the three major platforms, plus a `SHA256SUMS.txt`.

=== ":fontawesome-brands-linux: Linux"

    ```bash
    curl -LO https://github.com/lmentrix/bootforge/releases/latest/download/bootforge-v0.1.0-linux-x86_64.tar.gz
    tar xf bootforge-*-linux-x86_64.tar.gz
    sudo install bootforge-*/bootforge /usr/local/bin/
    ```

=== ":fontawesome-brands-apple: macOS"

    ```bash
    curl -LO https://github.com/lmentrix/bootforge/releases/latest/download/bootforge-v0.1.0-macos-arm64.tar.gz
    tar xf bootforge-*-macos-arm64.tar.gz
    sudo install bootforge-*/bootforge /usr/local/bin/
    # First run: allow the binary in System Settings → Privacy & Security if Gatekeeper blocks it.
    ```

=== ":fontawesome-brands-windows: Windows"

    1. Download `bootforge-…-windows-x86_64.zip` from the releases page.
    2. Extract `bootforge.exe` somewhere on your `PATH`.
    3. Open **Terminal (Admin)** and run `bootforge list`.

Check the download (BootForge can verify itself once you have any copy):

```bash
bootforge hash bootforge-v0.1.0-linux-x86_64.tar.gz --expect <sha256 from SHA256SUMS.txt>
```

## Building from source

You need a C++17 compiler, CMake ≥ 3.20 and git. All third-party libraries are
fetched automatically if they are not installed system-wide.

=== "Linux (Debian/Ubuntu)"

    ```bash
    sudo apt install build-essential cmake ninja-build git \
                     zlib1g-dev liblzma-dev libzstd-dev     # optional: .gz/.xz/.zst support
    git clone https://github.com/lmentrix/bootforge.git && cd bootforge
    cmake --preset release
    cmake --build --preset release
    ctest --preset release
    sudo cmake --install build/release
    ```

=== "Linux (Fedora)"

    ```bash
    sudo dnf install gcc-c++ cmake ninja-build git zlib-devel xz-devel libzstd-devel
    git clone https://github.com/lmentrix/bootforge.git && cd bootforge
    cmake --preset release && cmake --build --preset release
    ```

=== "macOS"

    ```bash
    xcode-select --install
    brew install cmake ninja xz zstd pkgconf
    git clone https://github.com/lmentrix/bootforge.git && cd bootforge
    cmake --preset release && cmake --build --preset release
    ```

=== "Windows (Visual Studio)"

    ```powershell
    git clone https://github.com/lmentrix/bootforge.git
    cd bootforge
    cmake -S . -B build
    cmake --build build --config Release
    ctest --test-dir build -C Release
    # → build\Release\bootforge.exe
    ```

=== "Windows (cross-compile from Linux)"

    ```bash
    sudo apt install mingw-w64 ninja-build
    cmake --preset windows-cross -G Ninja
    cmake --build --preset windows-cross
    # → build/windows/bootforge.exe (fully static)
    ```

### Build options

| Option | Default | Description |
|---|---|---|
| `BOOTFORGE_BUILD_TESTS` | `ON` | Build the doctest unit tests and CLI end-to-end tests |
| `BOOTFORGE_WITH_ZLIB` | `ON` | `.gz` support (zlib) |
| `BOOTFORGE_FETCH_ZLIB` | `ON` | Download and build zlib when it is not installed (e.g. Windows) |
| `BOOTFORGE_WITH_LZMA` | `ON` | `.xz` support, if liblzma is found |
| `BOOTFORGE_WITH_ZSTD` | `ON` | `.zst` support, if libzstd is found (via pkg-config) |
| `BOOTFORGE_WARNINGS_AS_ERRORS` | `OFF` | Treat compiler warnings as errors (CI uses `ON`) |

The configure step prints a summary of what was enabled:

```text
-- BootForge 0.1.0
--   gzip (.gz) support : ON
--   xz   (.xz) support : ON
--   zstd (.zst) support: ON
--   tests              : ON
```

### Libraries used

| Library | Used for | License |
|---|---|---|
| [CLI11](https://github.com/CLIUtils/CLI11) | Sub-commands, option parsing, `--help` | BSD-3 |
| [{fmt}](https://github.com/fmtlib/fmt) | Fast, type-safe output formatting | MIT |
| [nlohmann/json](https://github.com/nlohmann/json) | `--json` machine-readable output | MIT |
| [zlib](https://zlib.net) | gzip decompression | zlib |
| [liblzma](https://tukaani.org/xz/) | xz decompression (optional) | 0BSD |
| [zstd](https://github.com/facebook/zstd) | Zstandard decompression (optional) | BSD |
| [doctest](https://github.com/doctest/doctest) | Unit tests | MIT |

Hashing (SHA-256, SHA-1, MD5, CRC-32), partitioning and FAT32 formatting are
implemented in BootForge itself, so the core library has no mandatory runtime
dependencies.
