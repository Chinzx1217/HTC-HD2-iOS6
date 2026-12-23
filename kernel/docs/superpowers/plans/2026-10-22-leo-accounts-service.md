# Leo original Accounts service implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans inline; independent review already run53_accounts_review.

**Goal:** Resolve the captured main-thread wait by restoring the original service it calls,only if controlled testing confirms the path.

**Architecture:** Compare originalRUN53 with a clone that activates the unchanged Accounts LaunchDaemon. Use native Apple account-type/Social call and UI,not a mocked callback. Preserve all source images,plist,binaries,signatures and inverse rootfs delta.

**Tech Stack:** Original iOS6 framework/daemon,local HFSX clone,ARMv7 native QEMU. Any owned test executable uses existing reviewed legacySHA1ad-hoc format,never Apple identity and never a production requirement.

**Spec:** docs/ios6-run53-blocco-social-accounts-2026-10-22.md.

## Global constraints

- Commit evidence/plan before productionrootfschange;preserveRUN53 and currentcardlog.
- No onlineupload,deletion,ejection,credentialread,GPU/freedreno or charging changes.
- No diagnostic-only release,no claimofphysicalfixfromQEMU.

## Review focus

- Correct Accounts method,not a nearby exported symbol or accounts enumeration.
- Actual callback/result,not merely job/PIDpresence.
- Service dependencies,initialization and callbackqueueing remain testable alternatives.
- Exact plist bytes/ownership and unchanged binaries/signatures.
- Native testing must exceed the previous freeze interval.

## Task: verify and restore original service

- [x] Acquire and CRC-check new physicalRUN53 evidence,resolve stack/callers,independent review.
- [x] Confirm physicalrootfsidentity and reproduce exact account-type/Social wait on baseline or bounded native probe;retain RED evidence without changingbaseline.
- [x] Activate only original account daemon in a clone;verify plistmetadata/delta,inverse and unchangedbinaries.
- [x] Verify completed account response,same Socialpath and prolonged UI/Power/Photos on otherwiseidenticalnativeVM. Investigate failures before release.
- [x] Only if supported,produce completefunctionalbuild with report;preserve and do not overwritecardwithoutauthorizedfinalaction. Hardwarefailure remains openevenifsoftwaretestpasses.

## Verified implementation checkpoint

Fix7f87501c restores only original plist, exact delta1365B/inverse and every34559 existing file unchanged. Physical rootfs identity confirmed. Native261/263 both Accounts/Social TIMEOUT60 vs completed results; no fixture/bootstrap/cache changes in this valid comparison. Guest265 uses production candidate0244a7f2092fac2121ff7da1f9bbe0e9313c51493b84a2d5b8c25ba6e749d031, no helper. Home/page2/Spotlight, Photos with native screenshot displayed and Power-black/wake have been captured; prolonged interaction completed:557s guest time,100gestures,3power/wakecycles,normal final main-thread event wait,no captured abort. Native results do not certify phone behavior. Full RUN54 package uses unchanged RUN53 kernel and corrected rootfs. ZIP29membersCRC/SHAverified,807676264B,SHA581e83ecf50d4f3164ba3d8cf33b0baf09f1b00abc79917fe03c230f1754962e. Build local only, not installed on SD. No SD write planned before an explicit installation request.
