# RUN56 touch and statusbar implementation plan

> **For agentic workers:** use executing-plans for parent work and dispatching-parallel-agents for independent touch/statusbar investigations. Preserve shared build and VM ownership.

**Goal:** Correct Notification Center edge gesture, deliver two-contact Type2A HID and truthful Wi-Fi statusbar in a complete preserved build.
**Architecture:** Extend existing native transport/HID; isolate Notification Center's actual failed boundary; reuse original iOS consumer state where possible. No cosmetic simulated connectivity.
**Tech Stack:** freestanding C/C++, iOS6 ARM binary ABI, owned Python verification, native QEMU, HFS clones/MAGLDR.
**Spec:** docs/superpowers/specs/2026-10-22-run56-touch-statusbar.md

## Global Constraints
Preserve RUN55 and all originals. No SD writes/upload/credential reads/GPU/audio/charging modifications. No RF/FPS/Internet claims from emulator. No repeated invariant suites without relevant code changes. Human already authorized execution and technical decisions.

## Review Focus
- Contact0/1/2 transitions, removal of first contact, reorder/crossing and no false lift on bus failure.
- Pending queue saturation commits tracking only after enqueue, no truncated variable event.
- Edge gesture failure must have a discriminating baseline/fix test, not be attributed to multitouch without evidence.
- Wi-Fi disconnect, stale RSSI/generation and no config must remove icon, not show stale bars.
- Build contains exact tested root/kernel and reverses byte for byte without Apple signature forgery.

### Task 1: Source/runtime boundary investigation
- [ ] Preserve source checkpoint and RUN55 delivery hashes; read scoped sources and reproduce NC.
- [ ] Touch worker: actual Type2A two-point decoder and HID contract, tests fail before fix; no kernel build/VM control.
- [ ] Statusbar worker: read-only trace original consumer/producer boundary and propose minimum real integration; do not repeat known failed REA setup.
- [ ] Parent: trace NC configuration/HID dispatch and find a discriminating cause; record evidence and test before fix.

### Task 2: Native two-contact implementation
Files: IOS7LeoTouchTransport.h, leo_touch_transport.c, IOS7LeoTouchWire.h, IOS7LeoHIDTouch.cpp, scoped new tracking header and touch tests.
- [ ] RED actual decoder second-point loss, identity/release/reorder/invalid count and variable native event serialization.
- [ ] Implement bounded two-contact state, hand/children aggregation and actual queue byte sizes; preserve valid single-contact behavior and no fabricated coordinates.
- [ ] GREEN relevant touch/queue/wake tests and ARM compile; independent review before integration.

### Task 3: Notification Center and Wi-Fi integration
Files selected only after verified cause; owned adapters under tools if needed, minimal reviewed kernel changes.
- [ ] Record exact original ABI/state and a RED runtime proof for each integration.
- [ ] Fix actual NC boundary; verify original panel opens/closes and normal scrolling/Home/wake still work.
- [ ] Publish real qualified link/RSSI to statusbar through verified original path; verify disconnect/stale/noCFG clear, never fake Internet.
- [ ] Review material changes; leave any externally blocked hardware proof explicitly pending.

### Task 4: Complete deliverable
- [ ] New rootfs only if required, filesystem inventory/delta/inverse/fsck and owned signature checks.
- [ ] Fresh actual-candidate VM(s), two real contacts if emulator supports them, NC/normal UI/statusbar transitions; preserve all evidence.
- [ ] Full three-folder bootable release, readback hashes and ZIP CRC/SHA; report exact implemented fixes and physical limits. No automatic SD install.
