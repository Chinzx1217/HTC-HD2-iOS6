#!/usr/bin/bash
# chain.sh [FILMS]   builds and runs chain_test with the host FFmpeg of the YouTube app (cygwin libraries). Paths from W\youtube\samples.
export PATH=/usr/bin:$PATH
cd "$(dirname "$0")/.." || exit 1
Y=../youtube
sed "s/WORTH = 200000/WORTH = 100/" "$Y/app/index.c" > out/index_small.c        # the sample films are too short for the index otherwise
gcc -std=gnu11 -O1 -g -Wall -Wno-unused-parameter -Wno-unused-function -I app -I kernel -I "$Y/app" -I "$Y/out/ffmpeg-host/include" -o out/chain_test.exe tests/chain_test.c app/hd2vdec.c out/index_small.c \
  -L "$Y/out/ffmpeg-host/lib" -lavformat -lavcodec -lavutil -lm -lpthread -lbcrypt || exit 1
films=()
for f in "$@"; do films+=("$Y/samples/$f"); done
timeout 3000 ./out/chain_test.exe "${films[@]}"
echo "exit $?"
