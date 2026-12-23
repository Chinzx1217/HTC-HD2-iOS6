# Run22 display, storage and battery implementation plan

> **For agentic workers:** Use superpowers:executing-plans for root integration; independent domains use superpowers:dispatching-parallel-agents. User explicitly authorizes autonomous technical choices.

**Goal:** Reduce final-frame CPU copying and repeated SD reads; obtain bounded hardware timing/Power evidence; enable honest read-only battery telemetry.
**Architecture:** Two isolated PPP output buffers alternate, and completed RGB565 output can become the DMA_P source directly. Original framebuffer remains the independent fatal/CPU fallback target. Whole-frame ownership, real completion, no reused pending DMA buffers, inherited display geometry and clocks are preserved. Profiling/power snapshots reach reserved log space. Base SD cache serves and populates bulk reads without bypassing COW.
**Tech Stack:** XNU C/C++, MDP31, shared I2C, HFS file media, original iOS6, QEMU and host sanitizer tests.
**Spec:** docs/ios6-run21-hardware-performance-2026-10-14.md plus this scoped design.

## Constraints
Checkpoint9de2276; hardware report6578cfc; preserve run21 full/update copies and all originals. No SD writes/eject, upload, freedreno edits, global security bypass, charger/calibration writes or invented battery percentage. Hardware speedup/screen-off remain unproven until phone test. Fallbacks: leo_ppp=0 CPU; leo_ppp_direct=0 copied PPP.

- [x] Preserve complete run21 and update with verified hashes/readonly permissions.
- [x] RED/GREEN alternate PPP output bounds/lifetime and fatal restoration; register source only after real PPP completion, before new DMA_P kick. Fault latch prevents retry after unsafe completion.
- [x] Stage timings: source copy, clean, PPP, panel copy, drain/wait and total. Snapshot atomic with short IRQ mask; no output/storage from scanout. Bounded scheduler yields during display polling.
- [x] Persistent read-only Power counters, no guessed protocol change. Reserved logger samples capture requests0/1, hardware errors and applied level after ordinaryquota.
- [x] Cache-aware bulk read path with COW/media/error/low-memory semantics unchanged; sanitizer regressions.
- [x] Enable battery read-only telemetry registration, ready flags and stale property invalidation. SOC/temperature/charging remain unknown unless proven from pinned pack data.
- [x] RELEASE build and host tests; booter60 checks; QEMU default/direct-off/CPU regressions, Info/Home/Power and original fatal channel invariants.
- [x] Final review, local commit, new full/light delivery with hashes and essential hardware A/B test instructions. Preserve old build; do not write the physical card.

## Run22 integration ledger — 2026-10-15

- Checkpoint9de2276 and base6578cfc precede implementation. Original run20/run21 images and source untouched. User moved desktop delivery; run21 main delivery is now in Documents/HD2 - RUN21 - INFO E PPP.
- Implemented tasks1–5; first RELEASE build exit0 (build-release-20261014-213753.log). Root repeated full host verification20261015:66 unittest cases plus strict C99/C++11 storage ASan/UBSan suite, all passed. JSON build-logs/run22-host-tests-20261015.json retains results.
- Ruling: keep the existing backlight protocol and instrument native requests instead of guessing a Power fix. Existing log exhausts ordinary quota and cannot establish exact failure point; wrong protocol changes could break working wake. Physical screen-off remains unresolved until new phone evidence.
- Ruling: publish DS2746 telemetry as read-only IOService, not IOPMPowerSource. No pack calibration verified; a guessed SOC would mislead UIKit and user. Voltage/current may become readable on phone; no status percentage or charger control promised.
- Final review: independent run22_final_review found no critical or important source defect; ready as hardware candidate.
- Final: minor (deferred): reserved BOOTPOWER signature omits P1-only/invalid/notready changes. Their counters persist and appear on next tracked Power/off/error change; capped24 records prioritize real press and off transitions. Some isolated native requests may not reach SD.
- Final: coverage limitation: actual binding and fatal leo_refresh restore execute in sanitizer harness, with separate actual completion/late-DMA tests; no whole-presentation fatal-interleaving fixture. Keep phone verification requirement and CPU/copy fallback.
- Emulator evidence and delivery receipt to follow; do not infer hardware performance from QEMU. No changes to freedreno. No uploads or physical card writes/eject.

- Final verification complete: RELEASE071002 exit0/identical kernel; booter60/0; QEMU57/58/59 lock/unlock/Home/Settings/About; direct doubleHome and Power black/wake; actual alternating MMIO addresses;66host tests+storage sanitizers pass. Complete archive9files verified with SHA2563315315635869237321dc463588772c67fb044cf325120515df8fa18e568d9e1. User now prefers full builds; complete package is primary, existing light artifact preserved. Branch retained locally; no merge/push/cleanup. Phone test remains required.
