#!/bin/sh
# Build and run the host SDCC/SD-card simulation against the kernel's leo_sdcc.c.
set -e
HERE="$(cd "$(dirname "$0")" && pwd -P)"
SRC="$HERE/../../xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform"
OUT="${TMPDIR:-/tmp}/sdcc_sim"
cc -std=c99 -Wall -Wextra -O1 -fsanitize=address,undefined -I"$SRC" \
	"$HERE/sdcc_sim.c" "$SRC/leo_sdcc.c" -o "$OUT"
"$OUT"
