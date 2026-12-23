# Native iOS6 DHCP request launcher

This owned ARMv7 daemon reads the real IOS6LeoWiFiController service's single atomic NetworkConfiguration property. It does not fabricate an IOEthernetInterface registry or use Wi-Fi Settings/private IO80211 APIs. No FAT configuration, SSID, password or PMK is read or passed to subprocesses.

The kernel property must be a CFDictionary with:

| Field | Exact accepted type/value |
|---|---|
| Version | integral CFNumber, exactly1 |
| Ready | CFBoolean |
| AssociationQualified | CFBoolean |
| InterfaceName | complete ASCII CFString en0..en15; no embedded NUL/suffix/leading zero |
| Generation | positive integral CFNumber fitting signed64 |

Absent/malformed/not-ready/unqualified snapshots never start a command. Each poll reacquires the actual service and copies the whole dictionary once. Matching consumes its CF matching dictionary; the service port and copied property are released. Keys are retained for the daemon lifetime and released on exit.

## Requests and retries

When ready and qualified, the daemon runs only:

    /usr/sbin/ipconfig set <actual-interface-name> DHCP

Before every attempt it reads at most48353 bytes of that absolute path and requires exactly the original48352-byte member's SHA256:

    2972c4735d3934e2b020329cb5ff1638447517e693ba140560d2af9b259870b9

The original ipconfig is not modified or replaced. This is a consistency preflight; existing kernel exec/page/identity protections remain necessary and unchanged.

Arguments contain only the constant path, set, validated actual interface name and DHCP. Environment is a fixed PATH and LANG=C. Logs contain only interface name, generation, attempt count and whether the request command exited zero. No shell is invoked.

The daemon waits for its own child using waitpid(WNOHANG), with no overlapping children. A request has10 seconds before SIGTERM and another2 seconds before SIGKILL. It continues reaping a killed child before allowing another attempt. If a child remains uninterruptible/unreapable, further commands stay blocked rather than overlap; no lease or completion is invented.

Failed spawn, rejected ipconfig bytes, nonzero exit, signal and timeout use2/4/8/16-second retry spacing, at most5 attempts for an unchanged eligible connection. A generation or interface-name change, or loss/recovery of eligibility, starts a new bounded cycle. Stale-generation children are cancelled and their results do not complete a newer generation. Even an exit-zero response after cancellation is treated as a failed request. Shutdown terminates its own child and uses a bounded4-second cleanup loop.

Exit0 stops repeated requests for that eligible generation and is logged explicitly as lease unverified. It is NOT proof of DHCP lease, assigned address, route, DNS or Internet access. Native IPConfiguration and real bidirectional traffic still require runtime observation.

## Native build and identity

The build uses local clang/ld for armv7-apple-ios6.0, ARM instruction mode, PIE, strong stack protection and -Wall -Wextra -Werror. entry.c explicitly calls exit(main()); it does not return from a raw kernel/dyld entry into an undefined caller.

cf_abi.h/runtime_abi.h contain only stable C ABI scalar/pointer declarations, not private SDK structure layouts. build.py parses the original armv7 cache to require every used import and the exact library install IDs. The produced binary loads only:

- /System/Library/Frameworks/IOKit.framework/Versions/A/IOKit
- /System/Library/Frameworks/CoreFoundation.framework/CoreFoundation
- /usr/lib/libSystem.B.dylib

The original libSystem reexports the actual commonCrypto, compiler_rt, system C/kernel and dyld providers. The local TBDs are declaration-only link interfaces; no Apple library binary is fabricated or copied into the result.

The helper is honestly ad-hoc signed in the existing iOS6 SHA1 CodeDirectory0x20100 format: flags2, empty CMS, zero entitlements, owned identifier org.htcleo.wifi-dhcp. Existing legacy_sign is reused for command parsing and verification; no existing file is edited. codesign --verify --strict validates the result.

Build to a fresh directory inside the assigned analysis folder:

    python3 tools/leo-wifi-dhcp/build.py \
      "/workspace/HD2/private-reference/analysis/ios6-run43-wifi-dhcp-20261019/build-arm-1"

The initial artifact is already there. Preserve it; use a new build-arm-2/etc directory for any rebuild. BUILD.json records binary/CDHash/source identities and exact commands; CACHE-EVIDENCE.json records original-cache imports/load commands.

## Launchd handoff

The original embedded iOS6 launchctl reads LaunchDaemons from the original XPC
cache rather than discovering a new plist added to that directory. The
original cache's __xpcd_cache bplist contains 162 LaunchDaemons entries, none for
com.htcleo.wifi-dhcp. Installing the new plist alone therefore does not
bootstrap this owned helper; an explicit load of the new path does not supply
a new cached job.

Read-only extraction from the actual c572 rootfs confirms that its XPC section
at cache file offset 0x13ea8 is the original 82263-byte bplist, SHA256
cc362a6a12f5074f5f7548dcae779fda6b572395946b3c2b3f0fb07c9c604cb0.
The complete rootfs cache has SHA256
99cba4a9b24480cab864a8c3a598f26c48097ce993065138a4fa95122eff9f0d;
its other intentional changes do not change this XPC job table.

The unchanged source plist com.htcleo.wifi-dhcp.plist declares label
com.htcleo.wifi-dhcp, executable /usr/local/libexec/leo-wifi-dhcp, root,
RunAtLoad/KeepAlive true, log paths and ThrottleInterval 30. Its presence alone
is not evidence that launchd imported it.

Production submit bootstrap is REJECTED. In guest183 a diagnostic
/private/etc/launchd.conf submit did start the owned helper, but original
launchctl then crashed with NULL EXC_BAD_ACCESS / SIGBUS10 and normal cached
services did not start. Prior guest163 had a similar bootstrap crash.
Static analysis confirms submit's OnDemand=false gives unconditional
keepalive, but that semantic fact does not establish a safe bootstrap.
Do not ship that launchd.conf or claim submit preserves normal boot.
The original launchctl error-format failure remains a separate investigation.

The replacement candidate adds the exact owned plist dictionary to the
original LaunchDaemons cache dictionary. It starts from c572's rootfs/cache
without launchd.conf. All 162 original jobs and all other top-level values
remain deeply identical, including boolean/number types; only the exact
/System/Library/LaunchDaemons/com.htcleo.wifi-dhcp.plist key is added. The
actual cached owned job includes ThrottleInterval 30, unlike diagnostic
submit. Parent native boot/process validation is still required.

## Offline cache candidate generator

bootstrap_cache.py accepts only the pinned 240625750-byte actual input cache
SHA256 99cba4a9b24480cab864a8c3a598f26c48097ce993065138a4fa95122eff9f0d,
the exact original XPC section hash above and the unchanged owned plist
SHA256 43ad27c3ededb52f8210afaf190354c0dd835ceefd25e7c88e9a0b3873d7ac91.
It locates the exact cached XPC image/section from real cache/Mach-O tables,
requires 162 old jobs and absence of any owned key, adds only that job,
serializes the canonical bplist and pads BEFORE its offset table to retain
exactly 82263 bytes. Every cache byte outside the section is required identical.

The first trial retained 2-byte offset entries after moving the offset table
past 65535. Python parsed it but the actual host Apple parser rejected it.
That candidate1 is preserved with REJECTED.json and must not be installed.
The final generator retains the original 4-byte offset width, keeps 2-byte
object references and makes actual /usr/bin/plutil acceptance mandatory
BEFORE emitting any candidate. Host Apple parsing is stronger than Python
roundtrip alone, and is still not native iOS6 execution evidence.

The accepted offline candidate2 is:

    private-reference/analysis/ios6-run43-wifi-dhcp-20261019/cache-bootstrap-candidate-2/dyld_shared_cache_armv7

Full cache SHA256:

    d2e9fae6b4d1db4f0df31a55f31aa1c550a502ea70792b2496b255429bc4a8ae

Section SHA256:

    f55dd29887d664aa9e35916f399013bf7c562bd13eca7067d4963073c53bca83

The canonical plist is 50026 bytes; expanding its offset entries gives 53974
bytes, followed by 28289 bytes of padding before the offset table at 74335.
File pages 19..39 inclusive change, all in the original executable mapping;
instruction bytes outside the XPC section are preserved. MANIFEST.json records
every changed page's before/after SHA256 and VM address. section.original.bin
is the exact inverse: require the candidate's full output hash, restore only
that section and require the original full input hash.

Output directories and each artifact are created exclusively; existing files
are never overwritten or removed. A failed attempt is preserved for review.
A new directory is required for each deliberate new candidate:

    python3 tools/leo-wifi-dhcp/bootstrap_cache.py INPUT_CACHE NEW_OUTPUT_DIRECTORY
    python3 tools/leo-wifi-dhcp/test_bootstrap_cache.py INPUT_CACHE

The 17 actual-generator tests cover malformed/full input pins, changed job
bytes/schema, all old jobs and top-level values, duplicate/other owned keys,
boolean/number distinction, sizes/padding/table offsets, inverse equality,
outside-block changes, executable-page accounting and exclusive writes.
They require the Apple parser to accept the final wide-offset candidate and
reject the discovered narrow-offset defect.

The original local cache signature-offset field at 48 is 0 and remains 0.
This generator neither signs the cache nor creates Apple CMS/ad-hoc trust.
Parent must deliberately regenerate the existing exact local cache integrity
manifest/hash pin before any native boot: the candidate changes 21 pages in an
executable mapping. No helper identity, entitlement, VM/MAC grant or unrelated
cache policy changes are authorized by this tool. No rootfs, kernel or SD
installation is performed. No DHCP lease or Internet result is claimed.

## Host and artifact validation

    python3 tools/leo-wifi-dhcp/test.py
    python3 tools/leo-wifi-dhcp/test_artifact.py \
      "/workspace/HD2/private-reference/analysis/ios6-run43-wifi-dhcp-20261019/build-arm-1"

test_host.c includes the ACTUAL policy.c and daemon.c. Typed CF objects, IORegistry, original-file hash, clock, signals and process APIs are mocked; no real process, IORegistry or filesystem call is made by the tested daemon. ASan/UBSan and warnings-as-errors run17 invalid-type cases,12 name cases and17 complete daemon flows, including independent generation/name changes, requalification, spawn/nonzero-exit failures, max retries, cancellation, timeout/kill, wrong binary hash and service/key allocation absence.

The mock hash is a control-flow stub, not a test of CommonCrypto internals. The native build separately pins the actual extracted ipconfig bytes and confirms the CC_SHA256 export in the original cache. ARM helper execution and actual DHCP behavior are deliberately left to the parent runtime validation.

test_artifact.py verifies actual Mach-O CPU/file type, iOS6 minimum, PIE and explicit ARM entry symbol/LC_MAIN correspondence, complete ad-hoc page hashes, zero entitlement slots, exact binary/CDHash, pinned ipconfig digest bytes and launchdaemon schema. It never executes the ARM helper.

## Exact owned-helper code-page hardening

The Leo-only kernel predicate in xnu/bsd/sys/leo_wifi_dhcp_integrity.h matches
only CodeDirectory SHA1 eb982be03c6fa07760c628069037d656affef8a0, the existing
owned artifact whose complete SHA256 is
a2e19691fdd0c9a3f1c9098d279c674a5f360b2ee51318048d0da30b1e0b7d92.
It is ORed into the existing CS_HARD and per-page check_hash clauses in
ubc_subr.c. This forces page hashes for this exact helper despite the local
legacy default check_hash=FALSE. All other existing predicates remain intact.

This is hardening, not Apple trust or an execution allowlist. The helper keeps
its honest ad-hoc signature and zero entitlements; this predicate grants no
identity, entitlement, VM/MAC exception or authority to execute. Root owns any
separate exact local execution-policy integration. No Photos authority,
manifest or SpringBoard approval is changed here. Future helper rebuilds
require deliberate review and a new pin; unknown CodeDirectories do not match.

The host test includes the actual kernel header and checks the exact CDHash,
NULL, all160 one-bit mutations and zero/FF values. The read-only artifact
verifier pins both whole-file SHA256 and actual signed CodeDirectory SHA1 to
literal approved values, independently of BUILD.json. Neither test executes
the ARM helper; native kernel compilation and runtime page-corruption
enforcement checks remain parent validation.
