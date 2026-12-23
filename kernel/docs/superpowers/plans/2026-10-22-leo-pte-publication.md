# Leo PTE publication ordering implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans inline. Keep original evidence, do not delete workspace artifacts.

**Goal:** Correct a proven publication-order defect, if independent review confirms it, without claiming that this alone explains the physical crashes.

**Architecture:** The Leo pmap writes a PTE and calls pmap_flush_tlbs. Existing ARMv7 leaf routines invalidate first and DSB/ISB afterward; active-map PTE stores lack an explicit preceding completion barrier. Centralize only the required Leo publication boundary before flush dispatch. Do not alter cacheability, NX, page validation, ASIDs or unrelated board behavior.

**Tech stack:** XNU C, ARMv7, native host regression harness with explicit architectural boundary model, existing ARM RELEASE toolchain.

**Spec:** docs/ios6-run50-nuovi-log-notte-2026-10-21.md and preserved Linux htcleo 52a4109e arch/arm/include/asm/tlbflush.h in analysis/ios6-run51-wifi-auth-20261021/tlb-order-study.

## Global constraints

- Only a causally explained protocol defect may be changed; no claim of physical crash/stutter resolution from VM.
- No new diagnostic-only release, SD write, credentials read, upload, deletion or ejection.
- Preserve GPU/freedreno, battery and charging, signatures and all permission policies.
- Baseline checkpoint e9a4cd37 and all original binaries remain preserved.

## Review focus

- Is there already an effective barrier after the PTE store on every reachable active-map path?
- Are the real assembly helpers the same instructions linked into the production kernel?
- Can a table walk refill an old PTE between TLBI and the existing post-TLBI DSB?
- Does an inactive pmap remain safely published before later activation?
- Does the regression model distinguish architecture-permitted interleaving from actual observed phone timing?

## Task 1: establish defect, correct boundary, verify

Files: xnu/osfmk/arm/pmap.c, tools/leo-photos-runtime/test_pte_publication.py; original copies/evidence under analysis/ios6-run51-wifi-auth-20261021/tlb-order-study.

- [x] Independent read-only review of reachability, existing ordering and correction scope. If disproven, record and do not patch.
- [x] Build a regression around the actual pmap_flush_tlbs C body and actual compiled leaf-helper instructions. Substitute only unavailable CPU/PTE-memory boundary. Observe the stale translated-page outcome with an explicitly permitted delayed-store/table-walk interleaving. This is not a model of measured Scorpion timing.
- [x] Record real RED from the production code, not a harness parse or build error. Cover active user ASID, shared/kernel global, ASID-disabled, inactive and already committed stores.
- [x] Add only the missing Leo completion barrier before dispatch, if review and test support it.
- [x] GREEN focused regression and existing memory/VM suite. Native compile plus review must precede any release candidate.
- [x] Preserve results and commit; do not copy a new build to SD or label physical Wi-Fi/stutter fixed.

## Ledger

2026-10-22: no production patch yet. Firecrawl retrieved the public pinned Linux original; local SHA f7e5e39dde67d231b86ed8afdbd4a273058b73f2fd5b922b15d99b74cb2f5b33. Reviewer tlb_order_review dispatched with no conversation history. Missing prior DSB is a candidate architectural defect; causal attribution to specific RUN50 exceptions remains unproven.

Review before implementation: tlb_order_review independently confirms reachable missing publication DSB; locks, WT page-table stores, ASID coherency flags and TTBR reads do not supply it. Recommends one barrier inside flush_self, preserving inactive-map path and trailing DSB/ISB. Physical crash causality remains unknown.

RED-validated-before-patch.log: four genuine stale-translation failures (active ASID, global shared, no ASID, kernel); inactive/context-switch and already committed store controls pass. Earlier fixture setup failures (SDK discovery, variable shadowing, ENTRY_NP macro) are retained and do not count as RED.

Post-review: pending_valid and zero-descriptor cases added; inactive path extracts real context-switch instructions. Baseline6/9failures,corrected9/9;whole memory suite32/32. Mutation removing actual activation DSB detected exactly one failure. Native compile141bindings474relocations and61boot checks pass. No SD write. VM247/249 boot/UI checks in progress. Report docs/ios6-pte-publication-2026-10-22.md.

Completion: source correctiond4eb293e;full localRUN52 packaged after successful VM247/249 regression;all8ZIPmembersCRC/SHAverified. Keep this branch and worktree; no merge,push,archive,delete,upload orSDwrite. Hardware Wi-Fi and crash/stutter causality remain open. Next heartbeat reads final report, does not rerun completed tests without new evidence.
