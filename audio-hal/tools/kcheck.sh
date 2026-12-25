#!/bin/bash
export PATH=/usr/bin:/bin:$PATH
# Syntax-only check of one iokit C++ file against the exported kernel headers (no kernel build, writes nothing).
X="${XNU:-$(cd "$(dirname "$0")/../.." && pwd)/xnu-hd2/xnu}"   # kernel tree; XNU=... for another place
E="$X/BUILD/obj/EXPORT_HDRS"
O="$X/BUILD/obj/RELEASE_ARM_QSD8250_LEO"
CL=/e/Tools/ndk-r23c/android-ndk-r23c/toolchains/llvm/prebuilt/windows-x86_64/bin/clang++.exe
"$CL" -target armv7-apple-ios6.0 -fsyntax-only -x c++ -std=gnu++98 -fno-rtti -fno-exceptions -fno-builtin -nostdinc -O2 \
 -Wall -Wno-unused-parameter -Wno-deprecated-register -Wno-unknown-warning-option -Wno-nullability-completeness -Wno-inconsistent-missing-override -Wno-overloaded-virtual \
 -DKERNEL -DKERNEL_PRIVATE -DXNU_KERNEL_PRIVATE -DPRIVATE -DDRIVER_PRIVATE -D__MACHO__=1 -DAPPLE -DNeXT -D__APPLE_API_PRIVATE -D__APPLE_API_UNSTABLE -DARM -D__arm__ -DARCH_PRIVATE -DIOASSERT=0 \
 -DBOARD_CONFIG_QSD8250_LEO -DARM_BOARD_CONFIG_QSD8250_LEO \
 -I"$O/iokit/RELEASE" -include "$O/iokit/RELEASE/meta_features.h" \
 -I"$E/iokit" -I"$E/libkern" -I"$E/osfmk" -I"$E/bsd" -I"$E/pexpert" -I"$E/security" -I"$E/libsa" -I"$E" \
 -I"$X/EXTERNAL_HEADERS" -I"$X/iokit" -idirafter "$X/osfmk/libsa" -idirafter "$X/osfmk" -I"$X/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform" "$@" 2>&1 | grep -E "error|warning: .*IOS6LeoAudio|IOS6LeoAudio[^ ]*:[0-9]+:[0-9]+: warning" | head -40
echo "exit ${PIPESTATUS[0]}"