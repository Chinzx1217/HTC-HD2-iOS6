#!/bin/bash
# Build leo-touchdiag boot.img. Runs in the Ubuntu VM (arm-none-eabi-gcc,
# mkbootimg). Usage: build.sh <srcdir> <outdir> <genericbooter-repo> <gb-rev>
# The 8x8 console font is taken from GenericBooter at the given revision.
set -euo pipefail
SRC=$1 OUT=$2 GB=$3 GBREV=$4
mkdir -p "$OUT"
export SOURCE_DATE_EPOCH=0
git -C "$GB" show "$GBREV:arch/arm/plat-htchd2/consolefont.c" > "$OUT/consolefont.c"
CFLAGS="-march=armv7-a -marm -mfloat-abi=soft -mno-unaligned-access -O2 -ffreestanding \
 -fno-builtin -fno-common -fno-pic -nostdlib -Wall -Wextra -Werror -Wno-unused-parameter \
 -ffunction-sections -fdata-sections"
arm-none-eabi-gcc $CFLAGS -c "$SRC/entry.S" -o "$OUT/entry.o"
arm-none-eabi-gcc $CFLAGS -c "$SRC/touchdiag.c" -o "$OUT/touchdiag.o"
arm-none-eabi-gcc $CFLAGS -c "$SRC/proccomm.c"  -o "$OUT/proccomm.o"
arm-none-eabi-gcc $CFLAGS -w -c "$OUT/consolefont.c" -o "$OUT/consolefont.o"
arm-none-eabi-gcc $CFLAGS -T "$SRC/link.ld" -Wl,--gc-sections -Wl,-Map,"$OUT/touchdiag.map" \
 -Wl,--build-id=none "$OUT/entry.o" "$OUT/touchdiag.o" "$OUT/proccomm.o" "$OUT/consolefont.o" -lgcc -o "$OUT/touchdiag.elf"
arm-none-eabi-objcopy -O binary "$OUT/touchdiag.elf" "$OUT/touchdiag.bin"
arm-none-eabi-objdump -d "$OUT/touchdiag.elf" > "$OUT/touchdiag.dis"
PYTHONPATH="$(dirname "$0")/../scripts/pyshim:${PYTHONPATH:-}" mkbootimg --header_version 0 \
 --kernel "$OUT/touchdiag.bin" --base 0x11800000 --kernel_offset 0x00008000 \
 --ramdisk_offset 0x00a00000 --second_offset 0x00f00000 --tags_offset 0x00000100 \
 --pagesize 2048 --board leo-touchdiag --cmdline="" -o "$OUT/touchdiag.img"
sha256sum "$OUT/touchdiag.bin" "$OUT/touchdiag.img"
