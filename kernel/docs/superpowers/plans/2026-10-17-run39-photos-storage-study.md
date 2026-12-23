# Photos storage hypothesis and persistence study

> For agentic workers: use systematic debugging and executing-plans; no production patch is authorized by a failed storage hypothesis alone.

**Goal:** Reproduce original Photos failure on frozen RUN38, test whether real additional filesystem capacity changes it, and define a later persistence design.

**Architecture:** Disposable local QEMU disks/images, same native kernel and application/framework bytes, vary only volume capacity. Preserve RUN38 and physical SD. Read original native exception/authorization chain; do not substitute a fake allow result. Persistence design is documentation only until other bugs stabilize, per user.

**Tech stack:** Existing htcleo QEMU, HFSX images, FAT32 virtual SD, production RUN38, offline Mach-O/ARM analysis.

## Constraints

- No modification to delivered RUN38 or physical microSD. No uploads/eject/deletion.
- No Photos/TCC/Sandbox fake grants, dummy extensions or global signature bypass.
- Preserve originals and record hashes of all experiment inputs.
- Separate physical SD capacity, HFS free space, and RAM-overlay write capacity.
- No claim of phone success from emulator results.
- Do not implement persistence yet: user requests it after current bugs are solved.

## Tasks

- [x] Read native previous failure and source filesystem contract. Header RUN38 shows 146.414MiB free in 1782611968-byte HFSX; native previous exception says photo-data access denied.
- [x] Baseline fresh VM with unchanged RUN38, capture current original Photos exception and free-space state; no storage spoof.
- [x] Grow a clone of the actual filesystem with supported HFS tools, verify integrity and unchanged executable forks; place in a genuinely larger virtual FAT32 SD. Do not merely change advertised block counts.
- [x] Repeat same original app operation with identical kernel/services. Distinguish first failure from possible downstream database/free-space constraints.
- [x] Independently study authentic authorization dependency closure and smallest faithful next implementation.
- [x] Document persistence architecture, power-loss/flush/recovery tests and recommendation for later, without enabling physical writes.
- [x] Commit findings/handoff; report observed results and limits in Italian, including whether a 32GB purchase addresses current failure.

Evidence and limits: `docs/ios6-run39-foto-storage-2026-10-17.md`. Study complete; Photos fix and durable storage implementation remain future work. No new production build was generated.
