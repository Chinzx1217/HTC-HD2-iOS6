# First Rejected Graphics Events Implementation Plan

> **For agentic workers:** Execute inline as assigned by the parent; use the executing-plans/TDD workflow.

**Goal:** Retain the first eight actual rejected graphics methods independently of the existing lifetime first16 event store.
**Architecture:** Portable fixed RAM store, written under the existing try-only graphics guard. Peek is non-consuming; a successful logger append is followed by sequence-checked commit.
**Tech Stack:** C/C++ header and driver, Python unittest compiling production helper and extracted production callsites with ASan/UBSan.
**Spec:** Parent assignment in current thread, RUN28 rejection evidence in the adjacent analysis report.

## Global Constraints

No rendering, return-code, ownership, timeout, clock, HID, card or build changes. No hot-path IOLog or SD writes. Do not edit IOS7LeoSDLogger.cpp. Lifetime capacity eight; preserve original reason and error bits.

## Review Focus

Test successes and nonmethod errors never consume capacity; late errors survive first16 quota; first8 remain immutable after19 errors; peek survives failed/busy commit; lost counts saturate and metadata preserves exact reason/PID/client/generation/transaction/surface.

## Task

- [x] Write tests against the production helper and extracted note/peek/commit callsites; run RED.
- [x] Create IOS7LeoGraphicsRejection.h with flat event/timestamp store and first8 admission.
- [x] Wire actual rejected methods in IOS7LeoDisplay.cpp and export peek/commit, under the existing guard, without changing frontend results.
- [x] Run focused tests GREEN, focused sanitizer/callsite tests (parent owns full suite after concurrent edits), and diff checks.
- [x] Commit only new header, display source, test and plan; give the parent exact logger integration instructions.

Validation: RED recorded two expected failures before implementation; GREEN two focused tests with ASan/UBSan and strict host compiler warnings. Parent owns logger append/commit integration and complete suite after concurrent touch work.
