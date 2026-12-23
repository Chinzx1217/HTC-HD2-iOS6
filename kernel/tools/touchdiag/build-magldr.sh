#!/bin/bash
# Build the leo-touchdiag payload as a MAGLDR "AD SD" zImage (+ startup.txt).
# Runs in the Ubuntu VM. Usage: build-magldr.sh <srcdir> <outdir> <gb-repo> <gb-rev>
set -euo pipefail
SRC=$1 OUT=$2 GB=$3 GBREV=$4
mkdir -p "$OUT/DIAG"
export SOURCE_DATE_EPOCH=0
git -C "$GB" show "$GBREV:arch/arm/plat-htchd2/consolefont.c" > "$OUT/consolefont.c"
CFLAGS="-march=armv7-a -marm -mfloat-abi=soft -mno-unaligned-access -O2 -ffreestanding \
 -fno-builtin -fno-common -fno-pic -nostdlib -Wall -Wextra -Werror -Wno-unused-parameter \
 -ffunction-sections -fdata-sections"
arm-none-eabi-gcc $CFLAGS -c "$SRC/zhead.S"     -o "$OUT/zhead.o"
arm-none-eabi-gcc $CFLAGS -c "$SRC/entry.S"     -o "$OUT/entry.o"
arm-none-eabi-gcc $CFLAGS -c "$SRC/touchdiag.c" -o "$OUT/touchdiag.o"
arm-none-eabi-gcc $CFLAGS -c "$SRC/proccomm.c"  -o "$OUT/proccomm.o"
arm-none-eabi-gcc $CFLAGS -w -c "$OUT/consolefont.c" -o "$OUT/consolefont.o"
# Note: no --gc-sections here, so the zImage header is never dropped.
arm-none-eabi-gcc $CFLAGS -T "$SRC/link-magldr.ld" -Wl,-Map,"$OUT/zImage.map" \
 -Wl,--build-id=none "$OUT/zhead.o" "$OUT/entry.o" "$OUT/touchdiag.o" "$OUT/proccomm.o" "$OUT/consolefont.o" \
 -lgcc -o "$OUT/zImage.elf"
arm-none-eabi-objcopy -O binary "$OUT/zImage.elf" "$OUT/DIAG/zImage"
arm-none-eabi-objdump -d "$OUT/zImage.elf" > "$OUT/zImage.dis"

cat > "$OUT/DIAG/startup.txt" <<'EOF'
set mtype 2524
set KERNEL zImage
boot
EOF

# Verify the zImage header fields against the real file size.
python3 - "$OUT/DIAG/zImage" <<'PY'
import struct, sys
d = open(sys.argv[1], "rb").read()
magic, start, end = struct.unpack_from("<III", d, 0x24)
ok_nop = all(struct.unpack_from("<I", d, i)[0] == 0xe1a00000 for i in range(0, 0x20, 4))
print("size          = %d" % len(d))
print("8 no-ops      = %s" % ok_nop)
print("magic @0x24   = %#010x (want 0x016f2818)" % magic)
print("start @0x28   = %#x (want 0)" % start)
print("end   @0x2c   = %d (want %d = file size)" % (end, len(d)))
assert ok_nop and magic == 0x016f2818 and start == 0 and end == len(d), "zImage header mismatch"
print("zImage header OK")
PY
sha256sum "$OUT/DIAG/zImage"
echo "--- folder for the SD card: $OUT/DIAG (startup.txt + zImage) ---"
ls -l "$OUT/DIAG"
