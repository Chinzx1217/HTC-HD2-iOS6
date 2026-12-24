#!/usr/bin/bash
# build_ffmpeg.sh ios|host   FFmpeg 7.1.6 (LGPL 2.1, unchanged source), only the parts the player needs -> out/ffmpeg-ios or out/ffmpeg-host.
# ios: armv7 with NEON, clang of the NDK. There is nothing to link against, so tools/fake_ld.py answers configure's questions
# FFmpeg refuses paths with a space: run it from a drive letter for the folder youtube (subst T: ...\\work\\youtube; afterwards subst T: /d).
# from the list of what the phone's iOS 6 really exports. host: for the PC test, plain C.
set -e
export PATH=/usr/bin:$PATH
W=$(cd "$(dirname "$0")/.." && pwd)
kind=$1
src="$W/dl/ffmpeg/src"
b="$W/out/ff-$kind"
mkdir -p "$b"
cd "$b"
rel=../../dl/ffmpeg/src
common="--prefix=../ffmpeg-$kind --disable-everything --disable-autodetect --disable-programs --disable-doc --disable-network
 --disable-avdevice --disable-avfilter --disable-swscale --disable-swresample --disable-postproc --disable-debug --disable-pixelutils
 --disable-iconv
 --enable-decoder=h264,aac,mp3float,mpeg4,h263,ac3,vp8,amrnb --enable-parser=h264,aac,mpegaudio,mpeg4video,ac3,vp8
 --enable-demuxer=mov,matroska,mpegts,aac,mp3,avi"
if [ ! -f ffbuild/config.mak ]; then
	if [ "$kind" = ios ]; then
		L=E:/Tools/ndk-r23c/android-ndk-r23c/toolchains/llvm/prebuilt/windows-x86_64/bin
		SDK=E:/Tools/ios-sdk/iPhoneOS9.3.sdk
		T="-target armv7-apple-ios6.0 -marm -mcpu=cortex-a8 -mfpu=neon -mfloat-abi=softfp"
		printf '#!/bin/sh\nexec "%s" -I -B "%s" "$@"\n' "$(command -v python)" "$(cygpath -m "$W/tools/fake_ld.py")" > ld.sh
		chmod +x ld.sh
		$rel/configure $common --enable-cross-compile --target-os=darwin --arch=arm --cpu=cortex-a8 --enable-neon --disable-thumb \
			--cc="$L/clang.exe" --as="$L/clang.exe $T" --ld=./ld.sh --ar="$L/llvm-ar.exe --format=darwin" --ranlib="true" --nm="$L/llvm-nm.exe" --strip=true \
			--host-cc=gcc --enable-pic --disable-runtime-cpudetect --enable-pthreads \
			--extra-cflags="$T -isysroot $SDK -fPIE -Wno-incompatible-sysroot -ffile-prefix-map=$rel=ffmpeg" 2>&1 | tail -60
	else
		$rel/configure $common --target-os=cygwin --arch=x86_64 --cc=gcc --disable-asm --enable-pthreads 2>&1 | tail -40
	fi
fi
[ -f ffbuild/config.mak ] || exit 1
make -j${JOBS:-2} install-libs install-headers 2>&1 | grep -v '^\(CC\|AS\|AR\|INSTALL\|GEN\|HOSTCC\|HOSTLD\)' | tail -40
ls -l ../ffmpeg-$kind/lib
