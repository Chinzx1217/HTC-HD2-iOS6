#!/bin/bash
# Build the HTC HD2 (QSD8250_LEO) XNU kernel with the host Xcode toolchain.
#
# The xnu makefiles cannot handle spaces in paths, so the build runs through a
# space-free symlink to this checkout. Logs go to build-logs/.
#
# Usage: tools/build-leo.sh [release|debug|development] [clean]
#
# release (default) and debug carry the iOS kernel personality (config_embedded,
# memorystatus, jetsam, freeze) that iOS 6 userland expects; development does
# not (see osfmk/conf/MASTER.arm). ARM defaults to -O0; RELEASE Leo
# selectively optimizes the explicit MakeInc.leo-cpu allowlist.
set -u

KCONFIG="${1:-release}"
REPO="$(cd "$(dirname "$0")/.." && pwd -P)"
# The generated makefiles record source paths through this link, so it must
# survive between builds: temporary directories are cleaned by the system and
# a vanished link breaks incremental builds ("No rule to make target").
LINK="${LEO_BUILD_LINK:-$HOME/.cache/xnu-hd2-src}"
mkdir -p "$(dirname "$LINK")"
LINK="${LINK%/}"

case "$LINK" in *" "*) echo "LEO_BUILD_LINK must not contain spaces: $LINK" >&2; exit 1;; esac
ln -sfn "$REPO" "$LINK"

cd "$LINK/xnu" || exit 1
mkdir -p "$REPO/build-logs"

if [ "${2:-}" = "clean" ]; then
	rm -rf "$LINK/xnu/BUILD"
fi

LOG="$REPO/build-logs/build-$KCONFIG-$(date +%Y%m%d-%H%M%S).log"
echo "source: $LINK/xnu"
echo "log:    $LOG"

# Host tools under SETUP/ are pre-C99 code; clang >= 16 made implicit int and
# implicit function declarations hard errors. Modern Xcode no longer ships the
# iPhoneHostSideTools sparse SDK; libmacho is re-exported by libSystem.
HOST_CC="$(xcrun -find cc) -Wno-error=implicit-int -Wno-error=implicit-function-declaration -Wno-error=int-conversion -Wno-error=incompatible-pointer-types"

make TARGET_CONFIGS="$KCONFIG arm QSD8250_LEO" \
	VERSDIR="$LINK/xnu" SRCROOT="$LINK/xnu" \
	SDKROOT=iphoneos \
	HOST_CC="$HOST_CC" HOST_SPARSE_SDKROOT=/ \
	DEPLOYMENT_TARGET_FLAGS="-miphoneos-version-min=6.0" \
	NO_DTRACE_SYMS=YES \
	> "$LOG" 2>&1
STATUS=$?
echo "exit:   $STATUS"
exit $STATUS
