# Offline Sandbox loader implementation plan

Goal: produce exact, bounded offline relocation and rejection evidence for later genuine native policy loading.

Architecture: standard-library Mach-O bounds parser; pinned exact donor/site manifest; exact named kernel/provider resolution; immutable result images and reports. Spec: DESIGN.md and docs/research/run39/photos-authorization-contracts.md. All files stay in this directory. No commits, SD/rootfs writes, production wiring or execution.

Review focus: malformed extents and integer bounds; changed/omitted/duplicated relocations; Thumb/data confusion and unresolved symbols; section zero-fill and explicit metadata rebasing; overlapping mappings and partial output on failure.

- [x] Write behavioral fixtures/tests with literal expected relocation words, cleared/no output on rejection, zero-fill/protection preservation and original 465+9 site coverage; watch missing implementation fail.
- [x] Implement bounded Mach-O parsing and exact pinned-policy validation. Check actual relocation table/word/import/hook/initializer coverage against policy.
- [x] Implement symbol resolution and memory-only rebasing, requiring all six function exports plus actual metaclass-pointer-global in the pinned kernel. Preserve current symbol Thumb state; reject ambiguity and wrong code/data classes.
- [x] Run full new-tool tests with original donor and preserved kernel enabled; compare every relocation and unchanged byte outside explicit patches, prove current kernel without provider refuses.
- [x] Self-review, document exact API/readiness limits and send root the result for independent review. No commit requested.

Ledger: real relocation behavior observed RED before implementation; targeted regressions observed RED for kmod address fields, BSS imports, explicit aliases, C emission, final mapping collision and start order. Full original suite passed16/16. No commits or production edits, per root instructions. Final self-review completed; root independent review requested.

Rulings: explicitly choose genuine _memmove at only two alias sites; cost if wrong is native copy/ABI failure, with overlap/return semantics checked in current source. Honor real Thumb initcode and __KLD section conventions without claiming live page protections; all140 selected kernel imports are ordinary TEXT/DATA. Most105 hook ABI contracts remain native acceptance gates.
