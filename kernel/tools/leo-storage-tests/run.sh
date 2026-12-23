#!/bin/sh
set -eu
storage_root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
storage_output=$(mktemp -d "${TMPDIR:-/tmp}/leo-read-cache.XXXXXX")
storage_platform="$storage_root/xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform"
"${CC:-clang}" -std=c99 -Wall -Wextra -Werror -fsanitize=address,undefined \
  -I "$storage_platform" -c "$storage_platform/leo_cow.c" -o "$storage_output/leo_cow.o"
"${CXX:-clang++}" -std=c++11 -Wall -Wextra -Werror -fsanitize=address,undefined \
  -I "$storage_platform" "$storage_root/tools/leo-storage-tests/read_cache_test.cpp" \
  "$storage_output/leo_cow.o" -o "$storage_output/read_cache_test"
"$storage_output/read_cache_test"
printf 'Host test artifacts: %s\n' "$storage_output"

python3 -B "$storage_root/tools/leo-storage-tests/test_cow_demand.py"
