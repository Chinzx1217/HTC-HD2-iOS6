# Read-only local WiFi configuration

This prepares one explicitly configured network. It does not scan/select an
unknown SSID, join a network, set a connected flag, configure IP, change the radio,
read a real SD card in tests, or write any media.

The whole-card FAT32 root may contain the short-name file HD2WIFI.CFG
(SFN bytes "HD2WIFI CFG"). Maximum file size:1024 bytes. Missing/empty files mean
no configuration and therefore no join. Invalid content or filesystem state also
permits no join.

Strict ASCII keys:

- SSID_HEX= followed by exactly2..64 hex digits, preserving1..32 SSID bytes.
- SECURITY=OPEN or SECURITY=WPA2_PSK.
- PMK_HEX= followed by exactly64 hex digits, required for WPA2_PSK and forbidden
  for OPEN.

Hex digits may be upper/lowercase. LF/CRLF, blank lines and an optional final
newline are supported. Keys/security names are case-sensitive. Unknown/duplicate
keys, comments, whitespace around keys/values, non-ASCII/NUL input, bad hex and
incomplete configurations fail closed. A binary SSID may contain zero bytes;
it is not a C string. No passphrase field exists.

PMK is equivalent to a network credential; this format does not encrypt the file.
Neither parser nor loader logs it/file content or publishes it as an IORegistry
property. Keep input/config out of diagnostic dumps; erase the successful binary
configuration after its last use.

## Integration API

Include leo_wifi_config.h; link leo_wifi_config.c with existing fat_locator.c.
There is no allocation, platform API or global state in either new API.

1. Supply actual whole-media fl32_io: callback returns0 only for a complete
   readonly512-byte read; sectors is the actual whole-card count. The loader
   reads MBR/BPB itself; do not offset the callback to a FAT partition.
2. Heap-allocate distinct caller-owned leo_wifi_config_work and leo_wifi_config.
   The work object must not be on the kernel stack.
3. Supply finite fl32_limits.read_budget and directory_clusters1..128.
   expected_file_bytes is ignored. Insufficient budget denies config. Tests use
   4096reads/128directory clusters.
4. Call leo_wifi_config_load(&whole_media,&limits,work,config,&storage_error).
5. Only LEO_WIFI_CONFIG_OK(0) permits an attempt at that exact configured network.
   NONE(1)=missing/empty, INVALID(-1)=content/caller error,
   STORAGE(-2)=filesystem/chain/budget/read error. storage_error receives exact
   FL32_* result:OK for an empty/content-invalid file, NOT_FOUND for missing.
   No return value establishes association, authentication or link.
6. All supplied work scratch, including raw PMK hex, is erased with volatile
   stores before return. On error config is erased. After its last successful
   use call leo_wifi_config_clear(config) before release. Standalone parse cannot
   erase the caller's input.

fl32_read_root_file is an additive generic exact-SFN helper bounded to1024bytes.
It shares original MBR/BPB, cluster translation and FAT helpers. It validates the
full root-directory chain, rejects duplicate target entries/cycles/target overlap
with directory clusters, checks both FAT copies in mirrored mode (or selected
active FAT), and requires exact declared file-chain length in clusters. Canonical
zero-length entries require first cluster0. It does not scan unrelated file
ownership, modify FAT, authenticate card contents, or defend against concurrently
mutated media. Supply a stable readonly media/session.

Original fl32_locate and fl32_translate function bodies are byte-identical to
HEAD before this change. Existing rootfs lookup still uses its original policy;
only the new file API permits canonical empty files.

## Host verification

    PYTHONDONTWRITEBYTECODE=1 python3 tools/wifi-config-tests/test_config.py
    sh tools/leo-storage-tests/run.sh

Actual production C compiles as C99 with -Wall -Wextra -Werror and AddressSanitizer/
UndefinedBehaviorSanitizer. Sparse synthetic whole-card fixtures cover parser
boundaries and12000random byte inputs; missing/empty/fragmented files;128-sector
clusters; partial read/erasure; mirrored/active FAT; malformed MBR/BPB/ranges;
cycles, duplicates, wrong attributes, budgets and chain length. A real
fl32_locate fragmented HFS primary/alternate-header fixture preserves existing
rootfs checks/map/error behavior. Existing storage/cache/COW sanitizer tests run.

Test PMKs/SSIDs are synthetic. Host checks do not prove HD2 association, RF,
authentication, DHCP, encryption, connectivity or physical SD reliability.
