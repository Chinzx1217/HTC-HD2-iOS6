# Run23 selective CPU and About model plan

User requests autonomous execution through a full phone-testable delivery, including a safe HTC HD2 label in About. No approval handoff. Baseline checkpoint4d8c4fa on new branch ios6-run23-cpu-about; run22 full archived again read-only on Desktop and hash verified.

## Chosen scope

Selective -O2 for five bounded units: new pure scanout row wrapper, PPP staging, HFS/cache path, COW, FAT extent locator. Keep remaining kernel/board bootstrap, MMIO transport, scheduler and userland at their existing flags. Keep soft-float, disable vectorizers in the selected profile. Preserve volatile output accesses and all existing ownership/completion rules. Use existing per-object _CFLAGS_RM/_CFLAGS_ADD support; verify effective flags and generated ARM code. No GPU/Wi-Fi/audio/charger change, no timer/logging reduction in this comparison.

About: trace real Model data source first; cosmetic row-only change preferred. No global model/ProductType spoof or blanket N/A replacement. Keep signature requirements/entitlements, ad hoc SHA1 iOS6 compatibility if binary modification is required. Agent owns tools/leo-rootfs/about-model and new private-analysis files; root owns kernel/build/integration.

- [x] Baseline host suites66 plus storage sanitizers pass; record output.
- [x] RED: per-object flag guard/scope and source wrappers absent, golden output/bounds fixtures. GREEN: profile, real row helpers linked and PE calls updated; tests O0/O2 and sanitizer.
- [x] Preserve native Model evidence; build minimal reversible cosmetic change with validation; verify label in native Info via emulated physical input.
- [x] RELEASE build, effective compiler flag and ARM instruction audit; kernel/booter full embedding and60checks.
- [x] QEMU direct PPP, PPP copy, CPU with same new ROOTFS; lock/unlock/wallpaper/Home/doubleHome/Info scrolling/back/reopen/Power. No guest-memory UI injection. Timings are emulator evidence only.
- [x] Independent final branch review, source commit, complete three-folder package/archive; reread payload hashes; retain old package. Deliver essential phone test, no performance guarantee without hardware.

## Ledger

Design decisions root-selected under user's continuing autonomy; no workflow approval required. Existing checkout reused on a new feature branch to preserve compiled prerequisites, matching prior runs. No cleanup/deletion; no physical SD writes/eject, uploads or pushes. Full build only, no lightweight update requested.

## Integration results so far

- Baseline66 host cases+storage sanitizers passed. New CPU5 cases and About4 pass, integrated final total75 host unittest cases+storage suite; build-logs/run23-final-tests-20261015.json. Existing PPP buffer and storage/COW fixtures also passed compiled O2 with ASan/UBSan.
- RED/GREEN flagscope/wrappers and profile1->0->1 stale-object regression observed. Existing Make per-object hooks retained; allowlist forced rebuilds only.
- RELEASE084200 exit0; final actual compiler log exact five O2 units, others retain O0. Final ARM instruction audit for those units shows no VFP/NEON.
- Native cause: inherited model-number16zero bytes => native empty-string N/A. True Model getter reads OSData on IOPlatformExpertDevice. Region-info is AppleIP/A suffix, not userlocale; root decision clears only this unsupported Apple sales metadata before settingHTCHD2, keeping ProductType/hw.machine/serial unchanged. No native/ROOTFS/signature patch. Broader RegionInfo-consumer audit not established.
- Final reviewer run23_final_review found no critical/important defect; requested ledger update now applied. Hardware gain remains unproven; emulator/package acceptance pending.

- Final acceptance: QEMU61/62/63 exactHTCHD2, scroll/back/reopen and lock/unlock/Home passed; directphysicalHome/doubleHome/Powerblack+wakepassed. Fullarchive653066016bytes SHA256ab917ba8bc5580e4ed2f4e98406aef397699085ccf33ab8fc92602a04fdf8716 reread9files matchesfolder/manifest; sourcecommit4b009293. Ledger minor corrected. Full delivery only; all originals preserved; hardware improvement still pending.
