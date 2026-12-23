#!/bin/bash
# Reproducibly build cLK (HTC-Leo-Revival-Project/cLK) for the HTC HD2 as an
# HSPL-flashable LEOIMG.nbh. Runs in the Ubuntu VM.
#
# Usage: build-clk.sh <clk-repo> <revision> <htc-flasher-repo> <outdir>
#
# Deviations from the repo's own `compile` script, each with its reason:
#  - Compiler: arm-none-eabi-gcc 13 instead of CodeSourcery 2009q3 (x86-only).
#    Flags restore that compiler's semantics, which this 2011 code relies on:
#      -fno-delete-null-pointer-checks  target_early_init() writes the reset
#          vector to physical address 0 (target/htcleo/init.c:190); without the
#          flag GCC 13 replaces it with a `udf` trap.
#      -fwrapv -fno-aggressive-loop-optimizations  arm_mmu_init() and jtag.c
#          loops overflow signed ints (GCC warns "iteration N invokes UB").
#      -fno-strict-aliasing  old register/struct punning.
#      -mno-unaligned-access  crt0 enables alignment faults (SCTLR.A); GCC 4.4
#          never emitted unaligned accesses, GCC 13 does by default for ARMv7.
#  - nbgen.c built with -fsigned-char: its empty-sector test `sector[i]!=0xFF`
#    used x86 signed-char semantics; ARM64 Linux chars are unsigned.
#  - NBH packing by yang32.py (32-bit-exact yang), cross-checked byte for byte
#    against yang.c built from htc-flasher source with fixed-width types.
set -euo pipefail
CLK=$(cd "$1" && pwd) REV=$2 FLASHER=$(cd "$3" && pwd) OUT=$4
HERE=$(cd "$(dirname "$0")" && pwd)
export SOURCE_DATE_EPOCH=0 LC_ALL=C TZ=UTC
mkdir -p "$OUT"; OUT=$(cd "$OUT" && pwd)
WT=$(mktemp -d "$OUT/clk-wt.XXXX")
git -C "$CLK" archive "$REV" | tar -x -C "$WT"

FLAGS="-mno-unaligned-access -fno-delete-null-pointer-checks -fwrapv -fno-aggressive-loop-optimizations -fno-strict-aliasing"
make -C "$WT/lk" htcleo DEBUG=1 TOOLCHAIN_PREFIX=arm-none-eabi- CC="arm-none-eabi-gcc $FLAGS" -j4 > "$OUT/lk-build.log" 2>&1
cp "$WT/lk/build-htcleo/lk.bin" "$WT/lk/build-htcleo/lk" "$OUT/"
arm-none-eabi-objdump -d "$OUT/lk" > "$OUT/lk.dis"
if grep -qE '\budf\b' "$OUT/lk.dis"; then echo "FAIL: compiler inserted udf traps"; exit 1; fi

gcc -std=c99 -fsigned-char -O2 -o "$OUT/nbgen" "$WT/nbgen.c"
( cd "$OUT" && ./nbgen os.nb > nbgen.log )

python3 "$HERE/yang32.py" -F "$OUT/LEOIMG.nbh" -f "$OUT/os.nb" -t 0x400 -s 64 \
	-d PB8110000 -c 11111111 -v CLK1.4.0.2 -l WWE

# Independent second implementation: yang.c with only its on-disk integer
# types made fixed-width (unsigned long -> uint32_t), built natively.
Y="$OUT/yang-src"; mkdir -p "$Y"
cp "$FLASHER/src/yang.c" "$FLASHER/src/nbh.c" "$FLASHER/src/nbh.h" "$Y/"
sed -i 's/unsigned long sectiontypes/uint32_t sectiontypes/; s/unsigned long sectionoffsets/uint32_t sectionoffsets/; s/unsigned long sectionlengths/uint32_t sectionlengths/; s/#define _INCLUDE_NBH_H_/#define _INCLUDE_NBH_H_\n#include <stdint.h>/' "$Y/nbh.h"
sed -i 's/unsigned long magicHeader\[\]/uint32_t magicHeader[]/; s/"0x%lx", &header.sectiontypes/"0x%x", \&header.sectiontypes/; s/printf("\[\] 0x%lx --> %s\\n", header.sectiontypes/printf("[] 0x%x --> %s\\n", header.sectiontypes/' "$Y/yang.c"
( cd "$Y" && gcc -O2 -w -o yang yang.c nbh.c "$FLASHER/src/nbhextract.c" )
( cd "$OUT" && "$Y/yang" -F LEOIMG.yang.nbh -f os.nb -t 0x400 -s 64 -d PB8110000 -c 11111111 -v CLK1.4.0.2 -l WWE > yang.log )
cmp "$OUT/LEOIMG.nbh" "$OUT/LEOIMG.yang.nbh" && echo "yang32.py == patched yang.c: byte-identical"

python3 "$HERE/nbhcheck.py" "$OUT/LEOIMG.nbh" "$OUT/lk.bin"
rm -rf "$WT"
( cd "$OUT" && sha256sum lk.bin os.nb LEOIMG.nbh )
