# Scripting & automation

Every command supports `--json`, which prints a single JSON document on
stdout and suppresses all decoration. Prompts are impossible in JSON mode, so
destructive commands also need `--yes`.

## Examples

```bash
# The first ready USB drive
bootforge --json list | jq -r '[.[] | select(.removable and (.system|not) and (.mountpoints|length==0))][0].path'

# Is this image bootable via UEFI?
bootforge --json info image.iso | jq '.iso.uefi_bootable or .iso.efi_directory'

# Flash and capture the result
sudo bootforge --json write image.img.xz /dev/sdb --yes | jq .
```

```json
{
  "algorithm": "sha256",
  "bytes_written": 2147483648,
  "digest": "<sha256 of the image data>",
  "verified": true,
  "verify_seconds": 18.9,
  "write_seconds": 51.2
}
```

## Exit status

| Code | Meaning |
|---|---|
| `0` | Success |
| `1` | Error (bad arguments, I/O failure, refused target, declined prompt) |
| `2` | Command-line parse error |
| `3` | Verification failed / checksum mismatch / defects found by `check` |
| `130` | Cancelled with <kbd>Ctrl</kbd>+<kbd>C</kbd> |

## Unattended runs

```bash
sudo bootforge -q write image.iso /dev/sdb --yes --unmount
```

* `-q / --quiet` prints only warnings, errors and essential results.
* Without a terminal on stdin, BootForge refuses to run a destructive command
  unless `--yes` is given.
* When stderr is not a terminal, progress is printed as one line per 10 % so
  CI logs stay readable.
* `NO_COLOR=1` (or `--no-color`) disables colours; `FORCE_COLOR=1` forces them.

## Provisioning many drives

```bash
for dev in $(bootforge --json list | jq -r '.[] | select(.removable and (.system|not) and (.read_only|not)) | .path'); do
  sudo bootforge -q write image.img "$dev" --yes --unmount &
done
wait
```
