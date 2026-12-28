#!/usr/bin/bash
# build_host.sh OUTDIR   test_host.c with web-sites/tls/leotls.c for the PC; the Mbed TLS objects are web/out/host's
set -e
export PATH=/usr/bin:$PATH
cd "$(dirname "$0")/../../web"
M=dl/mbedtls-3.6.8
P=$M/3rdparty/p256-m
gcc -O1 -g -std=gnu99 -D_GNU_SOURCE -I../web-sites/test -Itls -I$M/include -I$M/library -I$P -I$P/p256-m '-DMBEDTLS_CONFIG_FILE=<hd2_mbedtls_config.h>' -DMBEDTLS_FS_IO '-DLEOTLS="../tls/leotls.c"' -Wall -Wextra -c ../web-sites/test/test_host.c -o "$1/new.o"
gcc -o "$1/new.exe" "$1/new.o" $(ls out/host/*.o | grep -v test_host.o)