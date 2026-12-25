#!/bin/bash
# Syntax-only check of the patched kernel files (apply.py out DIR first); writes nothing. As audio-hal/tools/kcheck.sh, all warnings of our files.
export PATH=/usr/bin:/bin:$PATH
X="${XNU:?set XNU to the folder xnu of the kernel tree}"
E="$X/BUILD/obj/EXPORT_HDRS"
O="$X/BUILD/obj/RELEASE_ARM_QSD8250_LEO"
CL=/e/Tools/ndk-r23c/android-ndk-r23c/toolchains/llvm/prebuilt/windows-x86_64/bin/clang++.exe
for f in "$@"; do
"$CL" -target armv7-apple-ios6.0 -fsyntax-only -x c++ -std=gnu++98 -fno-rtti -fno-exceptions -fno-builtin -nostdinc -O2 \
 -Wall -Wno-unused-parameter -Wno-deprecated-register -Wno-unknown-warning-option -Wno-nullability-completeness -Wno-inconsistent-missing-override -Wno-overloaded-virtual \
 -DKERNEL -DKERNEL_PRIVATE -DXNU_KERNEL_PRIVATE -DPRIVATE -DDRIVER_PRIVATE -D__MACHO__=1 -DAPPLE -DNeXT -D__APPLE_API_PRIVATE -D__APPLE_API_UNSTABLE -DARM -D__arm__ -DARCH_PRIVATE -DIOASSERT=0 \
 -DBOARD_CONFIG_QSD8250_LEO -DARM_BOARD_CONFIG_QSD8250_LEO \
 -I"$O/iokit/RELEASE" -include "$O/iokit/RELEASE/meta_features.h" \
 -I"$E/iokit" -I"$E/libkern" -I"$E/osfmk" -I"$E/bsd" -I"$E/pexpert" -I"$E/security" -I"$E/libsa" -I"$E" \
 -I"$X/EXTERNAL_HEADERS" -I"$X/iokit" -idirafter "$X/osfmk/libsa" -idirafter "$X/osfmk" -idirafter "$X/bsd" -I"$X/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform" "$f" 2>&1 | grep -E "error|IOS6Leo[^ ]*:[0-9]+:[0-9]+: warning" | head -40
echo "$(basename "$f") exit ${PIPESTATUS[0]}"
done
