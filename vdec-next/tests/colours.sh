#!/usr/bin/bash
export PATH=/usr/bin:$PATH
cd "$(dirname "$0")/.." || exit 1
Y=../youtube
gcc -std=gnu11 -O1 -w -I app -I kernel -I "$Y/out/ffmpeg-host/include" -o out/colours.exe tests/colours.c -L "$Y/out/ffmpeg-host/lib" -lavformat -lavcodec -lavutil -lm -lpthread -lbcrypt || exit 1
timeout 60 ./out/colours.exe "$Y"/samples/*.mp4
