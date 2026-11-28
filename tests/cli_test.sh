#!/usr/bin/env bash
# End-to-end tests of the bootforge CLI using image files as "drives".
# Independent tools (fsck.fat, sgdisk, xorriso) are used when installed.
set -euo pipefail

BF="$1"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
cd "$WORK"
export NO_COLOR=1

pass() { printf '  \033[32mPASS\033[0m %s\n' "$1"; }
fail() { printf '  \033[31mFAIL\033[0m %s\n' "$1"; exit 1; }
have() { command -v "$1" >/dev/null 2>&1; }
# Portable "extract N MiB starting at 1 MiB".
part() { dd if="$1" of="$2" bs=1048576 skip=1 count="$3" 2>/dev/null; }

"$BF" --version | grep -q "bootforge" || fail "--version"
pass "version"

# --- format: MBR ------------------------------------------------------------
"$BF" -q format mbr.img --size 128M --label CLITEST -y
[ "$(wc -c < mbr.img | tr -d ' ')" = "134217728" ] || fail "format --size created wrong size"
"$BF" --json info mbr.img | grep -q '"scheme": "MBR"' || fail "info sees MBR"
if have fsck.fat; then
    part mbr.img p.img 127
    fsck.fat -n p.img >/dev/null || fail "fsck.fat on MBR/FAT32"
fi
pass "format mbr + fat32"

# --- format: GPT ------------------------------------------------------------
"$BF" -q format gpt.img --size 256M --scheme gpt -y
"$BF" --json info gpt.img | grep -q '"scheme": "GPT"' || fail "info sees GPT"
if have sgdisk; then sgdisk -v gpt.img | grep -q "No problems found" || fail "sgdisk -v"; fi
if have fsck.fat; then
    part gpt.img p.img 254
    fsck.fat -n p.img >/dev/null || fail "fsck.fat on GPT/FAT32"
fi
pass "format gpt + fat32"

# --- format: superfloppy ----------------------------------------------------
"$BF" -q format sf.img --size 64M --scheme none -y
if have fsck.fat; then fsck.fat -n sf.img >/dev/null || fail "fsck.fat superfloppy"; fi
pass "format superfloppy"

# --- invalid label must not touch the target ---------------------------------
if "$BF" -q format bad.img --size 64M --label "WAY_TOO_LONG_LABEL" -y 2>/dev/null; then fail "long label accepted"; fi
[ ! -s bad.img ] || fail "target modified despite invalid label"
pass "label validation"

# --- write + verify, raw and compressed ---------------------------------------
head -c 3000000 /dev/urandom > src.img
"$BF" -q write src.img out.img -y
cmp src.img out.img || fail "raw write"
SUM=$("$BF" hash src.img | awk '{print $2}')
"$BF" -q write src.img out2.img --expect "$SUM" -y || fail "--expect correct"
if "$BF" -q write src.img out3.img --expect 0000000000000000000000000000000000000000000000000000000000000000 -y 2>/dev/null; then
    fail "--expect wrong accepted"
fi
[ ! -e out3.img ] || fail "--expect mismatch still wrote"
pass "write raw / --expect"

for c in gzip xz zstd; do
    have "$c" || continue
    "$c" -c src.img > src.img.c 2>/dev/null
    "$BF" -q write src.img.c out.$c -y || fail "write $c"
    cmp src.img "out.$c" || fail "$c output differs"
    pass "write $c"
done

# --- hash against coreutils ------------------------------------------------------
if have sha256sum; then
    [ "$("$BF" hash src.img | awk '{print $2}')" = "$(sha256sum src.img | awk '{print $1}')" ] || fail "sha256"
    pass "hash sha256 == sha256sum"
fi
"$BF" hash src.img --expect "$SUM" >/dev/null || fail "hash --expect"
if "$BF" hash src.img --expect deadbeef >/dev/null 2>&1; then fail "hash --expect mismatch exit code"; fi
pass "hash --expect"

# --- ISO inspection ----------------------------------------------------------------
if have xorriso; then
    mkdir -p root/EFI/BOOT root/isolinux
    head -c 2048 /dev/urandom > root/isolinux/isolinux.bin
    head -c 4096 /dev/urandom > root/EFI/BOOT/BOOTX64.EFI
    xorriso -as mkisofs -quiet -o live.iso -V LIVE_TEST -b isolinux/isolinux.bin -no-emul-boot \
        -boot-load-size 4 -boot-info-table --protective-msdos-label root 2>/dev/null
    J=$("$BF" --json info live.iso)
    echo "$J" | grep -q '"volume_id": "LIVE_TEST"' || fail "iso volume id"
    echo "$J" | grep -q '"bios_bootable": true' || fail "iso bios"
    echo "$J" | grep -q 'BOOTX64.EFI' || fail "iso efi loader"
    pass "inspect iso"
fi

# --- check + wipe -------------------------------------------------------------------
truncate -s 32M scan.img 2>/dev/null || dd if=/dev/zero of=scan.img bs=1048576 count=32 2>/dev/null
"$BF" -q check scan.img --passes 2 -y || fail "check"
"$BF" --json check scan.img --quick -y | grep -q '"ok": true' || fail "check --quick"
"$BF" -q wipe gpt.img -y
if "$BF" --json info gpt.img | grep -q partition_table; then fail "wipe left a partition table"; fi
pass "check / wipe"

# --- safety -------------------------------------------------------------------------
if echo no | "$BF" format mbr.img 2>/dev/null; then fail "proceeded without confirmation"; fi
pass "refuses without confirmation"

echo "all CLI tests passed"
