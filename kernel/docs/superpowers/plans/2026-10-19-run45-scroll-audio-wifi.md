# RUN45 scrolling, exit animation, audio and Wi-Fi

Baseline fb4e2d1f RUN44, audio transport checkpoint1801c5df on codex-run45-audio. User requests real scrolling/exit-animation fixes alongside audio and Wi-Fi. Preserve RUN44 and physical microSD while investigating; no GPU/freedreno work, no uploads or deletion. Prefer full build only when concrete fixes and checks justify release.

## Evidence and next steps

- [x] Preserve user video; view contact sheet. Safari exit shows black statusbar interval before Home. This is not only missed animation frames.
- [x] Preserve entire SD log, CRC-check all2047records and verify exact RUN44 kernel. Three starts share the same package bootID; split at actual BOOT_START, not bootID alone. Last epoch has exhausted log capacity.
- [x] Frame analysis: sampled7.20/6.04/3.67s gaps precede SwapEnd; those backend calls finish15–35ms. No evidence to shorten DMA timeout/fake completion. Pageins/SDbusy accompany initial UI work, not demonstrated sole cause.
- [x] Animation static analysis: delivered UIKit/QuartzCore and31 focused SpringBoard methods unchanged; duration0.4s retained, no animation-disable preference. Native snapshot/prepare/synchronizeDrawing are candidate upstream boundaries.
- [x] Run new private QEMU195 baseline (191/193 preserved) through Safari/Settings and app exit, observe exact native snapshot/sync boundaries. No claim that model speed proves phone speed.
- [x] Wi-Fi: implement exact CIS-capped non-highspeed SDIO transfer profile after enumeration, prior firmware. Current144kHz/1bit download verifies70464B then hits120s whole-phase deadline. TDD real C fixture, rollback/error guards, pinned clock/card/host registers, no inventedclock or timeoutincrease.
- [ ] Audio: preserve45 passing protocol tests and complete live transport/DMA/calibration/codec/HAL path before daemon activation. Audio cores remain excluded until actual integration.
- [ ] Review/test concrete changes, build native kernel with sealed manifests, package complete MAGLDR build, boot model, report hardware-required checks honestly. Copy SD only when authorized scope and usable candidate established; never label diagnostics as a complete fix.

2026-10-20: see docs/ios6-run45-wifi-ui-2026-10-20.md for concrete results, unresolved animation/audio, native hashes and delivery gates. No physical SD writes yet.
