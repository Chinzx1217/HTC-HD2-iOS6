# RUN44 hardware follow-up implementation plan

> Execute inline with superpowers:executing-plans; user explicitly delegates technical decisions and requests no approval stops.

**Goal:** Correct reproducible SDIO and scheduling defects, preserve working battery/Photos/power, investigate volume end to end, release a complete coherent test candidate.
**Architecture:** Keep native BSD transport, original audio absence and BGRA direct PPP. Changes bounded to actual failures with regression tests, no global security changes.
**Spec:** docs/ios6-run44-hardware-followup-2026-10-19.md and current user report.

## Constraints and review focus
Preserve RUN43, originals and logs; no uploads/deletes/eject. Never print configuration secrets. No charger output/GPU changes. No physical Wi-Fi success claims from model results. Reject partial transfers and data FIFO residue even when DATAEND arrives. Preserve power edges and touch during queue pressure. Check invalid/no-CFG boot.

### Task1 Wi-Fi SDIO
- [x] Acquire physical log/config privately; checkpoint before source edits.
- [x] Compare CMD53 completion with pinned Linux and build a failing actual-transport case for observed status0x540.
- [x] Correct only proven status/PIO handling; preserve byte counts, hardware errors, bounded cleanup and full firmware readback. Run actual C suites.

### Task2 Frame latency
- [x] Trace IOSleep(1)/render worker priority and measured DMAwait stalls; reproduce scheduling failure in harness before modifying behavior. Retain real DONE fencing and output buffer ownership.
- [x] Run frame/power/touch regressions; compare same emulator workload without claiming hardware FPS.

### Task3 Volume
- [x] Trace GPIO matrix -> native Consumer packet -> backboardd -> volume/audio policy. Change only if root cause verified; preserve honest no-audio state and Home/Power. Native host down/up tests plus emulator UI if feasible.

### Task4 Complete delivery
- [x] Build RELEASE with private firmware preserved, verify bindings/relocs and full MAGLDR package; use RUN43 rootfs unchanged if userspace changes unnecessary.
- [x] Boot coherent whole image in QEMU; regress lock/wake/touch, Photos/screenshot and no-CFG radio off. Save evidence; release full build with accurate remaining hardware limitations. Only replace SD after logs backed up and whole-bundle verification.

Ruling: actual low-priority IOKit boundary explicitly declared, not global private headers. Logger/controller priority-order defect corrected and tested; no claim all physical stutters are gone. Volume investigation complete with no justified HID fix; remains unresolved pending audio/physical-edge evidence.
