# RUN48 Wi-Fi and Home stability plan

**Goal:** Correct proven association/CDC defects and the actual SpringBoard crash while preserving RUN47 Power/touch/battery.
**Architecture:** Follow Broadcom firmware event and control contracts; authoritative SSID/BSSID queries plus real KEYED state. No open-security fallback, fake link, credential logging or GPU changes. Keep original SD log and all builds. User requests autonomous execution, full functional builds, no approval interruptions.
**Evidence:** private-reference/analysis/ios6-run48-hardware-20261020T130254Z; log4764ad874a3f9f88b5a108b2534f2984a75a263f49fe8fe83d791ce3ac27d9e3;1835 CRC-valid records,one boot,RUN47 kernel verified. Firmware responds,SUPP6,RX18 before association timeout;second join fault-16,no link or DHCP. Several Power cycles result0 and touch remains ready. SB21 EXC_BAD_ACCESS0x43f00000,pc0xf66ca then restartPID32. Preserve as facts,do not infer all freezes caused by same stack.

- [x] Commit baseline and independent read-only analysis of separate Home/WiFi domains.
- [x] Reproduce valid zero-address KEYED event blocked by current matching rule; retain explicit nonzero mismatch rejection,currentSSID/BSSID,attempt isolation and failedkey denial.
- [x] Reproduce qualified-link CDC response exceeding poll slice but within control deadline. Implement bounded coherent verification without prematurely poisoning real transport or fabricating replies.
- [x] Map exact original SB bytes; fault context incongruent. Correct independently verified executable cache-publication contract and bounded hot VM diagnostics; physical crash/stutter causality remains unproven. No arbitrary SB binary patch.
- [x] Run appropriate source-derived tests and independent review,build two-passARM andMAGLDR60checks.
- [x] Boot isolated QEMU,exercise nativeUI Power/Home/Photo and real firmware network model with restricted connectivity. Never call modelWPA2 or physicalInternet proved without that evidence.
- [x] Prepare full new delivery and readable handoff with unresolvedlimits;physicalSD writes preserve backups/log/CFG.
