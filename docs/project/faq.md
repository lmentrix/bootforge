# FAQ

### How does BootForge compare to Rufus?

[Rufus](https://rufus.ie) is a mature Windows GUI application with many
features BootForge does not have (yet). BootForge's goals are different:

| | BootForge | Rufus |
|---|---|---|
| Platforms | Linux, macOS, Windows | Windows |
| Interface | Command line, JSON output, C++ library | GUI |
| Raw (dd) image writing + verification | :material-check: | :material-check: |
| Compressed images (gz / xz / zst) | :material-check: | :material-check: |
| MBR / GPT + FAT32 formatting | :material-check: | :material-check: |
| Bad-block & fake-capacity check | :material-check: | :material-check: |
| Checksum verification | :material-check: | :material-check: |
| ISO file-copy mode (Windows installers) | Roadmap | :material-check: |
| NTFS / exFAT / ext4 | Roadmap | :material-check: |
| Windows To Go, persistence, UEFI:NTFS | — | :material-check: |

### Why doesn't my Windows ISO boot after writing?

Windows ISOs are not hybrid images; they must be extracted onto a FAT32/NTFS
partition. BootForge warns about this in `info` and `write`. Use Rufus,
Ventoy or WoeUSB until ISO mode lands.

### The drive shows up as tiny / unreadable after writing an ISO

That is expected: the drive now contains the ISO's own partition table. Run
`bootforge format <device>` to turn it back into a normal drive.

### Is writing to `/dev/rdiskN` on macOS safe?

Yes — it is the same disk, accessed without the buffer cache, which is much
faster for large sequential writes. BootForge accepts both forms.

### Why is verification slower than I expected?

BootForge deliberately bypasses caches so it reads what is actually stored on
the flash. On cheap drives, reads can be surprisingly slow. Skip it with
`--no-verify` if you must — but verification is exactly what catches fake
and failing drives.

### Does BootForge phone home?

No. It never opens a network connection.

## Roadmap

- [x] Raw image writing with verification
- [x] gzip / xz / zstd streaming
- [x] MBR / GPT / FAT32
- [x] Bad-block and fake-capacity detection
- [ ] ISO file-copy mode (FAT32 with file extraction, UEFI:NTFS for > 4 GiB files)
- [ ] exFAT and NTFS formatting
- [ ] Persistent storage partitions for live Linux images
- [ ] Download & verify well-known images by name
- [ ] Graphical front end built on `libbootforge`
