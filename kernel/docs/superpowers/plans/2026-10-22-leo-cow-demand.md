# Leo COW demand reads implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans inline. Preserve originals and every release.

**Goal:** Remove eight unnecessary base-sector reads from allocation of each new RAM overlay page, preserving all unwritten bytes and partial I/O semantics.

**Architecture:** Existing leo_cow_entry flags carry eight sector-valid bits; prepare only reserves after complete capacity preflight, reads use RAM only for successfully written sectors. Keep page-granular overlay selection and the original IOKit loop.

**Tech Stack:** Production C99 COW; C++ actual-wrapper host harness, ASan/UBSan; ARM RELEASE toolchain.

**Spec:** docs/ios6-cow-demand-2026-10-22.md.

## Global constraints

- No physical SD writes, deletion, ejection, upload, GPU/freedreno or charging changes.
- RUN52 and original code retained; commit tests/plan before production changes.
- No hardware latency or Wi-Fi claim from host/QEMU. No diagnostic-only delivery.
- Existing volatile overlay remains volatile; budget/entry size and flags OCCUPIED1/DIRTY2 unchanged.

## Review focus

- Never expose uninitialized arena or partial descriptor bytes.
- Base failures retain exact errors and wrapper fault latch on actual reads.
- Capacity failure publishes no new entries or altered dirty data.
- Mid-page bulk reads must not bypass a dirty sector.
- Cache eviction or media invalidation must not hide overwrites or publish fallback data.

## Task: sparse-sector COW

Files: leo_cow.c/.h; tools/leo-storage-tests/cow_demand_test.cpp, wrapper_fixture.h, test_cow_demand.py; docs above. Production wrapper unchanged.

- [x] Independent design review and preserve originals at cow-demand-study; baseline c6045a00.
- [x] Add tests compiling actual COW and actual extracted doAsyncReadWrite; stand-ins only for unavailable IOKit descriptors/media/completion, real cache and extent translator. Cover eight sector positions, full/cross-page, collisions, limits, errors, cache lifecycle, zero/511 descriptor copies including previously dirty sectors, and actual bulk selection. Observe baseline failures due to eager reads, not compile errors.
- [x] Commit plan/tests before production change.
- [x] Implement valid bits in flags, no base reads in prepare, exact copy-before-valid and unchanged dirty accounting. Clarify header page semantics.
- [x] GREEN whole storage suite with sanitizers; native C/C++ compile; independently review diff/tests.
- [x] Build native kernel only after verified source improvement. Preserve RUN52; complete functional candidate plus VM regression if integration succeeds. Do not copy to SD or claim physical stutters/Wi-Fi solved.

Completion: checkpoint08f07f83;code55952fb3. 13COW+6cache GREEN,11/13fail on original,two dangerous mutants detected. ARM141/474,61bootchecks,VM251/253functional andpaused,Photos screenshot roundtrip andOPENisolatedDORA. RUN53 completeZIP9members verified;RUN52/microSD preserved. Hardware Wi-Fi/stutter proof remains open.
