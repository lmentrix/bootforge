# Verify downloads

A corrupted or tampered download produces a drive that fails in confusing
ways. Checking the published checksum takes seconds.

## Before writing

```bash
sudo bootforge write image.iso /dev/sdb --expect <published sha256>
```

The algorithm is inferred from the checksum length:

| Hex digits | Algorithm |
|---|---|
| 64 | SHA-256 |
| 40 | SHA-1 |
| 32 | MD5 |
| 8 | CRC-32 |

If the checksum does not match, BootForge stops with exit status `3` and
**nothing is written**.

## Standalone hashing

```console
$ bootforge hash -a all image.iso
sha256  2ed41192c458172a849e015e5a3aeec0a6492e8b8d4e9311bb619b1527fb8dc5  image.iso
sha1    7e4452857824f0067ba1c8467569234c44883dd1  image.iso
md5     d18fc24e8841f20f0d2e9134cf484bea  image.iso
crc32   44c6fdec  image.iso
```

All selected digests are computed in a **single pass** over the file. The
output format matches `sha256sum`, so it can be piped into existing tooling.

```bash
bootforge hash image.iso --expect 2ed41192c458…fb8dc5   # exit 0 = match, 3 = mismatch
```

## After writing

`write` computes the SHA-256 of the image data while writing and prints it,
then the verify pass compares the drive against the image byte by byte. Use
`--hash sha1|md5|crc32|none` to change or disable the digest.

You can also hash a drive directly — only the first *N* bytes matter, so
compare against a hash of the image itself:

```bash
sudo bootforge hash /dev/sdb   # hashes the whole device
```

!!! warning "Trust the source of the checksum"
    A checksum only proves the file matches *the checksum*. Fetch it over
    HTTPS from the project's own site and, where offered, verify its GPG
    signature.
