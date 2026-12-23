# Wi-Fi pending RX drain implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** Preserve a previously acknowledged receive indication until SDPCM reports no more frames.
**Architecture:** A persistent bit in the existing owner spans boot/control/poll operations; zero hardware header terminates draining. No new worker, timeout or security policy.
**Tech Stack:** Existing production C and MMIO/F2 ASan/UBSan fixtures.
**Spec:** docs/ios6-run54-wifi-cdc-2026-10-22.md

## Global Constraints
RUN54, rootfs, GPU, charging and microSD remain unchanged. No credentials read. Physical causality and Wi-Fi remain unproven until phone validation. All budgets and authentication/epoch gates remain intact.

## Review Focus
- W1C latch with multiple queued frames must not strand CDC behind event/data.
- Frame-limit continuation must survive into the next poll slice.
- Zero header terminates pending; idle polls must not issue F2 reads.
- Transport faults, malformed packets and incomplete reads remain fail-closed.
- Shared fixture must model empty FIFO faithfully without hiding real frame overreads.

### Task1: Reproduce on real production C
**Files:** new tools/wifi-tests/test_rx_pending.py and rx_pending_fixture.c; boot_fixture.c only adds valid empty-header behavior if needed.
**Interfaces:** existing leo_wifi_session_ioctl/poll/receive; synthetic endpoint has W1C latch and burst queue, no new production API.
- [x] Write CDC interposition, slice continuation and zero-header/idle tests; exercise actual leo_wifi_sdio.c. Observe behavioral RED before implementation.
- [x] Preserve logs and verify failure cause is stranded RX rather than malformed fixture.

### Task2: Minimal persistent drain and regression
**Files:** leo_wifi_sdio.c; shared fixture empty-header modeling.
**Interfaces:** internal probe.rx_pending only; public ABI unchanged.
- [x] Initialize pending0, latch frame indication, consume when pending, clear only on zero header. Preserve malformed/error paths.
- [x] Run new tests GREEN and complete tools/wifi-tests suite plus C harness. Compile real modified C ARMv7.
- [x] Fresh review, fix material issues with RED/GREEN; commit and record limitations. Do not overwrite/build/install RUN54 or create a diagnostic delivery.
