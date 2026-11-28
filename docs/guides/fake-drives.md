# Detect fake & failing drives

Counterfeit flash drives are everywhere: a "2 TB" stick for the price of a
sandwich typically contains 8–64 GB of flash and a controller that *lies*
about its capacity. Writes beyond the real capacity are silently dropped or —
more commonly — **wrapped around** onto earlier addresses, destroying data you
already stored.

`bootforge check` finds out.

!!! danger "Destructive"
    `check` overwrites the entire drive (or the part being tested). Back up first.

## Quick check (seconds to minutes)

```bash
sudo bootforge check /dev/sdb --quick
```

The quick mode tests ~512 blocks spread evenly across the drive, plus a dense
cluster at the very end where fake drives run out of real flash.

## Full surface scan

```bash
sudo bootforge check /dev/sdb --passes 2
```

Every block is written and read back. Up to four passes can be run, each with
a different pattern.

## How it works

Every test block starts with a small header followed by pseudo-random data:

```text
 0               8               16              24                      block size
 ┌───────────────┬───────────────┬───────────────┬──────────────────────────────┐
 │ "BFSCAN\0\1"  │ block index   │ pass number   │ splitmix64(pass, index) ⊕ k  │
 └───────────────┴───────────────┴───────────────┴──────────────────────────────┘
```

Because the data is unique per block **and** the header names the block it was
written for, BootForge can tell *what kind* of failure it sees:

| Read-back result | Diagnosis |
|---|---|
| Matches | Good block |
| I/O error | Unreadable block (worn or damaged flash) |
| Garbage / zeros | Data not retained |
| A valid header for a **different** block *j* | The drive maps two addresses onto the same cell: it wraps every *j − i* blocks |

From the aliasing distance BootForge estimates the drive's true capacity:

```text
  Tested         62.0 GiB
  Bad blocks     47104

✖ This looks like a FAKE-CAPACITY drive: it claims 62.0 GiB but appears to hold only about 16.0 GiB.
✖ The drive has defects — do not trust it with important data.
```

A constant pattern (all `0xAA`, say) cannot detect wrap-around at all: the
aliased block reads back the very value you expect. That is why the patterns
are seeded per block.

## Options

| Option | Default | |
|---|---|---|
| `--quick` | off | Sampled scan |
| `-p, --passes N` | 1 | 1–4 patterns (random, ⊕`0xAA`, ⊕`0x55`, ⊕`0xFF`) |
| `-b, --block-size` | 1M | Test granularity |
| `--limit SIZE` | whole drive | Only test the first *SIZE* bytes |

Exit status is `0` when no problems were found and `3` when defects were found.

!!! tip "Write caches"
    Between writing and verifying, BootForge flushes the drive and asks the OS
    to drop its cached copy of the device (`BLKFLSBUF` + `POSIX_FADV_DONTNEED`
    on Linux, `F_NOCACHE` on macOS, unbuffered I/O on Windows), so the verify
    pass reads from the flash, not from RAM.
