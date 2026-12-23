# RUN43 handoff — 19 October 2026

Workspace: private-reference/worktrees/claude-run34, branch codex-run43-battery-wifi. RUN42 physical baseline is preserved. No physical SD writes/eject/uploads or freedreno changes during this integration.

## Verified software and normal UI

- Battery checkpoint055ab0d7: native coherent/fresh IOPMPowerSource; actual signed SpringBoard unknown-state guard, unchanged entitlements and honest legacy ad-hoc signature. BB81100/1230mAh provisional estimate. No charger outputs changed.
- Native battery test index: private-reference/analysis/ios6-run43-native-battery-20261018/ARM-ACCEPTANCE.json (10 scenarios, EXPLICIT SYNTHETIC readings, not physical charger proof). Percentage visible then removed on unknown; separate production kernel has no replay-stage symbol.
- Guest179 normal battery kernel: real screenshot saved/opened in Foto, Home, all-black Lock, Power wake, unlock and post-wake touch. Evidence private-reference/analysis/qemu-hd2-ls-20261013/probe179/RUN43-UI-REGRESSION-179.json/.md. Guest179 paused preserving state.
- Wi-Fi real native C transport, explicit OPEN/WPA2 association qualification, native BSD IPv4/ARP/BPF adapter and resident whole-SD matching controller integrated. No config means no radio I/O. net_init_add barrier is after Ethernet setup; IOBSD alone is too early. TX output uses TryLock/copy, worker SDIO callouts are outside backend locks.
- Honest owned DHCP helper SHAa2e19691fdd0c9a3f1c9098d279c674a5f360b2ee51318048d0da30b1e0b7d92, CDEB982be03c6fa07760c628069037d656affef8a0. No entitlements. Exact CD forces hard/page validation through separate predicate, no trust grant. Original ipconfig SHA2972c473...70b9 remains unchanged.
- Host tests:86 transport/proc/boot/query/association cases;37 actual BSD adapter cases;27 actual controller/FAT cases and6 deliberate mutations detected;76 config groups+12000 fuzz inputs;31+1 logger budget before1856 with2 test groups;10 payload/4 configurator tests;DHCP17typed-invalid/12names/17daemon flows and160 CDbitflips. ASan/UBSan where applicable. Exact scopes in each tools/*/README.

## Kernel and private firmware

Intermediate final-logger kernel: analysis/ios6-run41-runtime-integrity-20261017/kernel-run43-wifi-final/link2, SHA3552f477a0b2c0df078e55f6507b3829bd496640017e247958d51091287f1f07; zImageb7f419487e1a713824bcf3aba2bf12145b6b9cec1488dacb66782530331937ac.141bindings474relocs/MAGLDR60of60. It still pins the previous cache and MUST be rebuilt if XPC cache data changes.

Private payload: analysis/ios6-run43-wifi-payload-20261019/IOS6LeoWiFiPayload-ruu.inc and PAYLOAD-ruu.json; generated include is ignored by Git. Exact owned stock RUU251976B firmware SHAe872f540138887d690b368b8931495cfb5684a395950753d5f889b917b38862f contains sup_wpa. This is stronger static evidence than CM firmware, NOT runtime authentication proof. Board table633B and all RF values unchanged; persisted locally administered port identity reused, never claimed factory MAC. No autojoin or downgrade. Credentials must be supplied locally with configura-wifi.py and HD2WIFI.CFG; do not publish that file.

## Important current bootstrap blocker

Adding the helper plist to System/Library/LaunchDaemons alone does not load it: actual XPC cache has162 jobs, no owned job. Rootfs-functional/ROOTFS.HFS SHAc5724cbfb0908aec91659cae361f1463b9239ef109a8cbcb875e44957eafe2cb preserves this intermediate state. Guest181 reaches native lockscreen, no helper. Original RUN42 rootfs and parent native-battery rootfs preserved.

REJECTED: rootfs-submitted/ROOTFS.HFS SHAe7070283...33318 adds native /etc/launchd.conf submit. Guest183 starts helper13, BUT original launchctl10 crashes EXC_BAD_ACCESS NULL while formatting Dubious permissions, preventing remaining cached jobs/UI. REJECTED.md marks it. Do not release or copy this rootfs. Native submit has keepalive semantics but this bootstrap is not viable here.

Next: add ONLY owned job to exact original XPC bplist section82263B inside already-local/unsigned cache; keep all162 jobs and every other value deeply identical. Same-size serialization with padding before offset table, full outside-section byte equality, strict original/new hashes and inverse. Update exact local cache identity/page hashes through existing generator; never disable seals, MAC, VM or signature validation. Rebuild/relink/package and test a NEW guest. Agent tools/leo-wifi-dhcp/bootstrap_cache.py is in progress; no production cache mutation at this checkpoint.

## Delivery and remaining hardware boundary

Build e consegne/HD2 - RUN43 - BATTERIA E WIFI - CANDIDATA is PREPARATION ONLY: kernel not yet installed there, rootfs to be replaced only after final guest passes. STATO-PREPARAZIONE.json records pending state. Never call this ready yet. Full normal build means ios6/ROOTFS.HFS + IOS7/BOOTLOG8.BIN + XNU6P/zImage/startup.txt. Boot XNU6P, keep lowercase ios6.

Actual Wi-Fi firmware execution on phone, supplicant support, router association, DHCP/address/route and bidirectional traffic remain unverified. Settings Wi-Fi/IO80211 not integrated; native Ethernet transport alone will not create the Wi-Fi toggle/icon. Battery UI on phone and charge termination/temperature safety unverified. Charger GPIO logic remains inherited, no new charging control. Foto Edit crash deferred. Persistence after real reboot still RAM COW and unresolved. Never infer hardware success from QEMU.


## Update: native cache-job bootstrap composed and linked

The replacement is implemented. Cache candidate2 SHA d2e9fae6b4d1db4f0df31a55f31aa1c550a502ea70792b2496b255429bc4a8ae adds only the owned job. Same82263B section, Apple plutil acceptance required; exact162 existing jobs and every other dictionary value preserved. The first narrow-offset candidate failed Apple parsing and is retained as REJECTED; do not use it. Tools bootstrap_cache.py +17 tests verify both parser and delta. Local manifest generator accepts only literal reviewed full hashes, now including candidate2; only21 executable-mapping page digests and full-file digest changed. All12 Photos runtime/VM tests pass, including every37591 executable cache page and per-page mutation rejection.

Rootfs-job-cache/ROOTFS.HFS SHA617fc1dbb570b5d1f79869f101a40196b882bed40a8e066855cd57d215dbbfe2 is composed from c572 with only same-size cache block edits; no launchd.conf. New kernel kernel-run43-job-cache/link2 SHA bbefda01f25b0cfd5e50bc298ff372ae2dbe24944a800592d986deec3099992f; zImagef0a962fa913cc0fffffff87501529f3e26a1297cebb4f4c1f4068ac65b287e95;141bindings474relocations/MAGLDR60of60.

Guest185 is the final no-CFG normal build: original launchctl exits cleanly0, DHCPpid15 runs together with backboardd13 and SpringBoard21, PPP frames completed withCPU0 in observed sample. Native UI regression still being completed. Guest187 uses the same build with an explicit synthetic OPEN HD2-QEMU config on its private virtual SD and -nic none. Firmware responds, session opens and first association command is accepted; this is model evidence only, not real RF or WPA2. No synthetic CFG belongs in production bundle.


## Network model acceptance

Guest189 uses same final kernel/rootfs as185 plus ONLY explicit HD2-QEMU OPEN config and -nic user,model=bcm4329,id=wifi189,restrict=on with local filter-dump. Actual PCAP verifies DISCOVER/OFFER/REQUEST/ACK with sameXID59e1469a, clientMACxx:xx:xx:xx:xx:xx, ACK10.0.2.15. Native ARP subsequently sourced10.0.2.15 shows adoption. No forcedIP/link or injected frames; no Internet/physicalRF/WPA2 claim. Files probe189/DHCP-PCAP-EVIDENCE.json, NETWORK-ACCEPTANCE.md and wifi-model.pcap. Normal guest185 preserves no-CFG radio-off path. Do not copy syntheticCFG to delivery.


## Final native regression and known remaining Photos UI issue

Guest185 final evidence RUN43-FINAL-UI-ACCEPTANCE.json: all24sealsverified, runtime_ready1/revoked0, services alive incl DHCP15/SB21/BB13/assetsd29/tccd26/Foto35. Original launchctl exits0. Foto opens; native screenshot creates completed ZGENERICASSET and appears as CameraRoll(1)/actual Home thumbnail after closing/reopening Foto via native multitasking. The existing open empty-library view did not automatically refresh; this is a known UNFIXED limitation, not loss of the screenshot. Its raw offline COW snapshot initially shows0B catalogue file just like known-good179 because vnode data/metadata were not forced to sync; do not misdiagnose that snapshot alone as encoder failure. Both offline SQLite copies report complete asset320x480. Force-reopen is an observed workaround only, not a notification fix. Powerblack all480x800RGBpixelszero and wake lockscreen captured. Detailed final UI evidence retained, no physical SD touched.
