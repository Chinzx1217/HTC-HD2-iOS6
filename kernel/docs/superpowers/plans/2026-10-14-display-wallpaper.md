# iOS 6 HD2: wallpaper, application size and CPU rendering

> For agentic workers: use superpowers:executing-plans; proceed autonomously under the user’s existing authorization.

**Goal:** Restore a stock visible wallpaper, enlarge native applications, and reduce unnecessary CPU rendering while preserving the hardware-confirmed run18 build.
**Architecture:** Preserve checkpoint ebe1a07b and the complete run18 artifacts. Use a separate run19 branch and separate rootfs/emulator images. Keep the original SpringBoard executable and the existing narrowly scoped backboardd entitlement bridge. Prototype a 320×480 logical framebuffer at scale1, expanding only final scanout to the physical480×800 panel; expose a boot argument for the previous480×800 canvas. This avoids the observed scratch-buffer assertion at global scale1.5 and lowers compositor pixel count by60%, without claiming a measured whole-frame improvement.
**Tech Stack:** Existing XNU C/C++, iOS6 stock software CoreAnimation, Python host tests, GenericBooter, QEMU HD2, HFS/FAT32 packaging.
**Spec:** User request in this chat (2026-10-14): visible wallpaper, larger applications, performance only where feasible, checkpoint before changes.

## Global Constraints
- First checkpoint committed before edits: ebe1a07bb4a3b33830b80b4c9f47a6ef0fad8e7f.
- Preserve originals, stock SpringBoard, existing security scope, legacy ad hoc compatibility and reversible artifacts.
- No physical microSD ejection, no hardware success claims for new fixes without hardware evidence.
- 5–10fps is the user’s visual estimate, not a benchmark.
- GPU is a feasibility audit; do not claim Adreno acceleration from MDP DMA or the emulator’s soft GPU backend.

## Review Focus
- Source pitch/allocation overflow or inconsistent geometry must be rejected before physical writes.
- All scanout writes remain bounded to480×800; original physical readiness/completion checks remain effective.
- Logical dimensions, surface descriptors and display size must agree.
- Native wallpaper format, ownership and variant selection must match original SpringBoard.
- Physical touch endpoints must map to the corresponding logical buttons; full-panel expansion changes aspect by11.11%, to be judged with actual screenshots.

### Task1: Native logical canvas and physical expansion
Files: xnu/pexpert/arm/leo_scanout.h, pe_qsd8250_leo.c, the two IOS7LeoDisplayBackend.h copies, IOS7LeoDisplay.cpp; tools/leo-rootfs/abort-diag/test_scanout_native.py.
- [x] Add differential/golden host tests for320×480 and480×800 BGRA/RGBA, padded pitch, undersized/overflow allocation and canaries. Run and observe failure before implementation.
- [x] Implement explicit source geometry and bounded nearest-neighbor expansion, retaining the existing physical MDP protocol.
- [x] Expose coherent logical primary geometry and a leo_ui_native=0 rollback knob.
- [x] Run host suite; build RELEASE and GenericBooter; test native lockscreen, Home, app, General and touch endpoints in an isolated QEMU image.
- [x] Record rendering timings as emulator-only evidence and retain the mode only if the native UI is stable.

### Task2: Wallpaper provisioning
- [x] Establish original SpringBoardUI lookup/migration contract using unchanged binaries and runtime evidence.
- [x] Provision selected stock wallpaper in a separate run19 rootfs with correct format/ownership and preserved source hashes.
- [x] Verify visible wallpaper at lockscreen and Home, with application launch unaffected.

### Task3: Performance and delivery
- [x] Measure CPU/compositor/scanout behavior in comparable QEMU runs; describe which improvements need hardware A/B timing.
- [x] Add further CPU optimization only if bounded, independently tested and justified by evidence; defer GPU integration if no viable existing driver is available.
- [x] Run full relevant checks, request independent final review, prepare reversible three-folder MAGLDR/microSD package and concise hardware instructions.

## Ledger
Checkpoint complete; baseline37 host tests pass. Branch ios6-run19-display-wallpaper. Original completed run18 package retained outside Git. Ruling: work on a separate branch in the existing checkout, because external build tools and source links are tied to this checkout and the user authorizes direct autonomous edits; generated experiments remain separate. Diagnosis: iOS6 app320×480 compatibility geometry differs from advertised480×800 framebuffer; global scale1.5 already caused stock SpringBoard scratch-size assertion. Native-canvas approach is an experiment until runtime proof.

Final ledger: all three tasks complete. Wallpaper repaired through stock native migration, no rootfs provisioning needed. Final probe37 validated. GPU deferred with source evidence; CPU canvas/inlining delivered. 39host tests,60booterchecks,1102CRCvalid/0invalid. Independent review clear after observer and line-ending fixes. Complete and delta archives fully hash/CRC verified. New hardware confirmation pending user test.
