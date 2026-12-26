#!/usr/bin/bash
# build_host.sh OUTDIR   test_host.c with the old (web/tls) and the new leotls.c (web-speed/tls) for the PC; the Mbed TLS objects are web/out/host's
set -e
export PATH=/usr/bin:$PATH
cd "$(dirname "$0")/../../web"
M=dl/mbedtls-3.6.8
P=$M/3rdparty/p256-m
F="-O1 -g -std=gnu99 -D_GNU_SOURCE -Itls -Itest -I$M/include -I$M/library -I$P -I$P/p256-m"
for w in old new; do
	[ $w = old ] && s=../../web/tls || s=../tls
	gcc $F '-DMBEDTLS_CONFIG_FILE=<hd2_mbedtls_config.h>' -DMBEDTLS_FS_IO -DLEOTLS="\"$s/leotls.c\"" -Wall -Wextra -c ../web-speed/test/test_host.c -o "$1/$w.o"
	gcc -o "$1/$w.exe" "$1/$w.o" $(ls out/host/*.o | grep -v test_host.o)
done
ls -l "$1"/*.exe
