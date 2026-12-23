# iOS 6.1.6 HD2: run15 scoped original SpringBoard check-in

## Root cause and evidence

The Oct 13 run14 card log was copied without modification to
`private-reference/analysis/boot-20261013-run14-audit/BOOTLOG8.BIN` and decoded.
It shows SpringBoard PIDs 20 and 22 sending Mach message 6003000, backboardd
PID 21 receiving it, and valid audit-trailer PID/version pairs 20/12 and 22/14.
No LEOCSOPS call occurs. `AppleMobileFileIntegrity` matching returns no service.

Actual iOS 6 Security cache analysis establishes why: `_SecTaskCopyValueForEntitlement`
at VA 0x32e417c4 calls the loader at 0x32e41820. That loader initializes an AMFI
service at 0x32e41a44 and uses IOServiceOpen/IOConnectCallMethod. The matching
string is `AppleMobileFileIntegrity` at VA/file offset 0x32e6b1d3/0x2e6b1d3.
Absent service takes the error path at 0x32e41880 without invoking csops.
The backboardd handler at 0x2704c calls its entitlement helper 0x1f570 at
0x2708c, then rejects false with KERN_FAILURE. These are static observations
corroborated by the hardware log; run15 execution still requires the phone.

This corrects the earlier reference report's source-only assumption that
iOS 6 Security reads the entitlement through csops. That older report and all
original logs remain preserved. REA's installed CLI was tried, but its Hopper
provider could not launch; the address evidence here comes from local Mach-O
parsing and Thumb disassembly with the installed Apple tools.

## Narrow repair

Only the helper call in the 6003000 handler is replaced with a relative Thumb
BL to VA 0x215c. Its 264-byte position-independent bridge occupies previously
zero RX header padding, file offsets 0x115c..0x1263. File size, segments,
permissions, load commands, other handlers and the shared entitlement helper
remain intact. Original behavior is attempted first. The compatibility path
requires mobile real/effective UID 501, an audit-token-bound valid executable,
the original SpringBoard CDHASH `a8d11673e9823b381811fccbc79e0e6919abf232`, and
a valid signed 3908-byte entitlement blob, followed by a final safe CDHASH
recheck to reject an executable change between reads. That manifest contains the true
`com.apple.backboard.client` entitlement. The kernel validates the blob's
SHA-1 before the size probe returns ERANGE. An older kernel refuses audited
operation 5 and the bridge fails closed.

Supporting XNU changes restore the real CodeDirectory SHA-1 instead of zero,
allow its existing read-only query to be bound to an audit token on LEO, and
retain/recheck executable vnode, identity version, transitions and CS_VALID.
Actual page SHA-1 comparison and CS_HARD rejection are restored for the
pinned original SpringBoard manifest. No new global protection bypass or fabricated Apple trust is added.

The port already omitted page hashes for other executables; this existing
policy is outside this repair. The original on-disk SpringBoard lacks CS_HARD/CS_KILL. The new kernel adds
CS_HARD only when its original manifest hash matches: changed pages are denied
even when they fault after check-in. The gate also requires CS_VALID. This is
not a claim that every existing code-signing policy has been restored. No global hardening change is bundled with the check-in fix.

## Legacy ad hoc signature

The original backboardd already uses CodeDirectory v0x20100, flags 2, SHA-1
type 1/20 bytes, 4096-byte pages, 81 code hashes, five special slots, and an
empty CMS wrapper. Refresh only the hashes of code pages 1 and 38. Retain the
exact 505-byte entitlement blob and 448-byte requirement blob. The latter
describes Apple dependencies, not a forged Apple signature on this daemon.
Independent `codesign --verify --verbose=4` accepts the patched file.

Original backboardd SHA256:
`aacf70a38fa9d1615f46e538088a076ccbf0653a08d4e7a62811764fb513f8f7`.
Patched backboardd SHA256:
`26a1e5dacf052e1dc2854488b251d0b62d879481ca1cc0b19989f4a17ccc8a4f`.
Original unchanged SpringBoard SHA256:
`9ef37904533a8ee7e986418c192ad6bcfef1659f9ffaefc9173da805666a7b44`.

## Build and verification

The current source includes preserved run14 bring-up changes. Backups of both
modified source files, the complete initial dirty diff, both original binaries,
old kernel and zImage are in `private-reference/ios6-work/run15-originals/`.
The complete original rootfs remains at `private-reference/ios6-work/build/ROOTFS.HFS`.
The VM's old inputs/artifacts are saved in `~/hd2-checkin-run15/backup/`.

RELEASE kernel compilation succeeded with the existing Xcode toolchain.
GenericBooter/DT build reports 60 passed, 0 failed. The final MAGLDR zImage
patches the builder's end-word sentinel to its actual 6363520-byte size; its
embedded kernel at offset 65568 matches the built kernel exactly. Logger
nonce and fresh template are matched. Both rootfs volume headers satisfy
the exact-size, clean, nonjournaled HFSX contract. `fsck_hfs -n -f` reports the
volume appears OK, exit 0; its raw-device open warning is followed by the
successful block-device check. Read-only owner-aware mounting verified uid 0,
gid 0, mode 0755 for both binaries and unchanged SpringBoard content.

Host tests exercise the real gate, actual extracted kernel routines, the
repository's software SHA-1 and controlled kernel-service boundaries. All 671
original SpringBoard pages pass; three deliberately changed pages are tainted.
Token/exec/error/reference cases deny as expected. The final source tests total 16, including rejecting changed pages under the
actual kernel policy and rejecting identity changes after the entitlement probe.
Host tests do not execute
the ARM bridge on the HD2 or prove framebuffer output.

## Hardware acceptance

Use the complete microSD package and its LEGGIMI.txt. Look for the entitlement
size/hash query succeeding, `LEOCHK lock_systemAppIsWaiting reached`, subsequent
system-app release, and actual visible UI. Photograph/video of the real iOS 6
lockscreen is the acceptance evidence; slider response is a separate touch
milestone. If a later blocker remains, preserve the complete BOOTLOG8.BIN.
