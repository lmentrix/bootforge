# Contributing

Thanks for helping make BootForge better! Bug reports, docs fixes and code are
all welcome.

## Development setup

```bash
git clone https://github.com/lmentrix/bootforge.git && cd bootforge
cmake --preset debug          # Debug build, warnings are errors
cmake --build --preset debug
ctest --preset debug
```

The end-to-end tests get more thorough when `fsck.fat` (dosfstools), `sgdisk`
(gdisk), `xorriso`, `xz` and `zstd` are installed.

Run the sanitizers before sending larger changes:

```bash
cmake -B build/asan -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"
cmake --build build/asan && ctest --test-dir build/asan
```

## Guidelines

* **Safety first.** Anything that writes to a drive must go through
  `authorize_target()` in the CLI. New destructive operations need tests
  showing they refuse unsafe targets.
* **Never test against real disks in automated tests.** Use
  `test::MemoryDevice` (see `tests/support.hpp`) or image files.
* **Platform code** lives only in `src/platform/<os>/`.
* **Style**: C++17, 4-space indent, 120 columns — run `clang-format -i` on the
  files you touched. Prefer clear names over comments; comment the *why*.
* Keep the core library free of mandatory third-party runtime dependencies.
* Update `docs/` and `CHANGELOG.md` for user-visible changes.

## Docs

```bash
pip install -r docs/requirements.txt
mkdocs serve          # → http://127.0.0.1:8000
```

## Pull requests

1. Fork and create a topic branch.
2. Make sure `ctest` passes and the build has no warnings.
3. Describe *what* changed and *why*; link related issues.
4. CI must be green on all platforms before merging.
