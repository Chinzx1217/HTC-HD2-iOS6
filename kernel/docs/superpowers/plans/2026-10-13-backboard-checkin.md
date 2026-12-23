# iOS 6 original SpringBoard check-in implementation plan

> Execute inline using superpowers:executing-plans. User explicitly delegates technical decisions and requests uninterrupted implementation; no design approval round is needed.

**Goal:** Deliver a reversible MAGLDR/microSD candidate that repairs the original SpringBoard's check-in without claiming a hardware lockscreen.

**Architecture:** Keep backboardd's original entitlement helper. Replace only the call at VA 0x2708c in the 6003000 handler with a small Thumb wrapper in verified unused RX header padding. If the original check fails, require UID 501, a kernel-validated audit token, the exact original SpringBoard CodeDirectory hash, and its valid entitlement blob. Restore the kernel's missing CD hash computation; bind its read to the audit token; validate original SpringBoard pages against the pinned manifest.

**Tech stack:** XNU C, ARMv7 Thumb, Python 3, existing GNU ARM toolchain in hd2vm, legacy Mach-O ad hoc SHA-1 signature, HFSX.

**Spec:** User request in this chat; root-cause evidence in private-reference/analysis/boot-20261013-run14-audit/.

## Constraints

- Preserve existing uncommitted modifications and every original artifact.
- No new global security bypass, no Apple signature fabrication.
- Apple artifacts stay outside Git. The original rootfs remains read-only.
- Rootfs and MAGLDR/log layout must satisfy current kernel contracts.
- Success means a locally validated hardware-test candidate; lockscreen success requires hardware proof.

## Review focus

- Invalid/stale token, wrong UID or wrong executable must fail closed.
- Changed original SpringBoard bytes must fail its scoped page verification.
- Wrong backboardd version or occupied padding must refuse patching.
- Signature must keep v0x20100, SHA-1, exact entitlement/requirement slots.
- Packaging must include startup.txt, matching kernel and fresh valid log header.

## Tasks

- [x] Preserve inputs and existing source diff; decode the latest card log.
- [x] Trace iOS 6 Security and check-in handler; establish AMFI service dependency.
- [x] Write and run failing gate tests, including wrong hash, uid, stale token and entitlement-read failure.
- [x] Implement the gate wrapper and targeted kernel identity support; run host tests and kernel build.
- [x] Apply length-preserving binary patch with preimage/hash checks; refresh only legacy code-page hashes; independently verify signature and differences.
- [x] Create and edit a rootfs copy, preserve ownership, detach, verify both HFS headers and filesystem.
- [x] Rebuild GenericBooter with frozen source revisions and verify kernel embedding/layout.
- [x] Produce complete ZIP, checksums, manifest, rollback originals and short Italian hardware instructions.
- [x] Obtain a fresh code review and resolve material findings; report hardware status honestly.

## Decisions and progress

The older check-in report inferred csops access from source alone. Actual iOS 6 Security at 0x32e41820 uses IOServiceOpen/IOConnectCallMethod through AppleMobileFileIntegrity; missing service prevents entitlement reading. New log confirms receipt with an audit trailer, but no csops invocation.

Current kernel sets CodeDirectory hashes and page comparison hashes to zero under the preexisting _NOTYET fallback. A mere CD hash pin would therefore be insufficient for byte identity. Restore metadata computation, and restore real page comparison only for the pinned SpringBoard manifest. Do not expand this task to unrelated existing policy.

Original full rootfs SHA256: eb56e579cfa6bac04bebda73a518ffcab06e70874d5b78e2c4eb69c581c86e25. Original backboardd SHA256: aacf70a38fa9d1615f46e538088a076ccbf0653a08d4e7a62811764fb513f8f7. Original SpringBoard SHA256: 9ef37904533a8ee7e986418c192ad6bcfef1659f9ffaefc9173da805666a7b44. Original SpringBoard CDHASH: a8d11673e9823b381811fccbc79e0e6919abf232.

Working in the existing ios6-run13-csops branch because the build uses generated paths and includes the user's current bring-up changes. Originals and the complete preexisting diff are preserved separately. The user's request authorizes direct project changes; no unrelated commits or resets.

Final review fixes: add safe audited CDHASH recheck after entitlement size probe; add CS_HARD only to the pinned SpringBoard image so changed pages cannot execute after check-in. Both findings reproduced as failing tests and fixed; no global enforcement change. Payload now 264 bytes. Hardware risk: scoped hard validation and normal private data relocations still require the phone test.

Final local verification: 16 host tests pass; RELEASE kernel and GenericBooter build pass (60/60); legacy signature independent verification passes; final HFS fsck exit0, both exact-volume headers pass; package checksums/logger/kernel embedding pass. No phone test performed. Original rootfs SHA256 remains unchanged. Deliverable: tester-package/ios6-run15-bbd-checkin-20261013.zip.
