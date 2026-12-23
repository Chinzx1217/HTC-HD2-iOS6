# Wi-Fi firmware authentication implementation plan

> **For agentic workers:** Use superpowers:executing-plans inline. Preserve the current hardware evidence and test one change at a time.

**Goal:** Stop a PSK status event from destroying valid LINK evidence, and qualify WPA2 using the firmware's current authentication state.

**Architecture:** LINK/NDIS_LINK and SET_SSID identify the AP. PSK_SUP is a status indication, not an independent AP replacement. After a fresh attempted join and KEYED indication, query GET_SSID, GET_BSSID, then GET_VAR sup_auth_status in separate bounded worker phases; publish only if identity, epoch and firmware KEYED=6 still agree. Open networks retain two phases. Fail closed on query failure, expiry or identity mismatch.

**Tech stack:** Existing C SDIO session, C fixtures with ASan/UBSan, ARMv7 kernel build.

**Spec:** docs/ios6-run50-esito-hardware-2026-10-21.md and user request prioritizing working Wi-Fi, then stutter.

## Global constraints

- No credential reads, public uploads, deletions, ejection, GPU changes or charging changes.
- Preserve originals and committed rollback. No claim of physical success from QEMU.
- No diagnostic-only delivery. An eventual full build must contain a functional correction and retain exact validation limitations.

## Evidence and remaining uncertainty

Original stock firmware: private-reference/analysis/ios6-run33-wifi-20261016/ruu-wifi-members/rtecdc.bin/rtecdc.bin, 251976 bytes, SHA256 e872f540138887d690b368b8931495cfb5684a395950753d5f889b917b38862f.
Static Thumb disassembly: 0x24140 status emitter; 0x24150 sets address argument r2=0, event46 at 0x24154; call 0xa214 at 0x2415e. Wrapper forwards null to ROM 0x1e004fd5. ROM fallback address semantics remain unknown; do not claim the event carries the local MAC.
Iovar table0x2bbb4 names sup_auth_status (string0x2b95a), id7/type7. GET id14 dispatch0x1083e ->0x10dbc ->0x2364c, writes status to output; state6 exists at0x23692. Extended status id8 calls0x236cc, also used by status emitter. This is Capstone static evidence, not REA evidence or execution.
Physical RUN50 FLAGS5->9->b is compatible with destructive identity handling; exact event MACs were not captured. The change corrects the host protocol assumption and adds authoritative authentication checks. It is not proof of the entire hardware root cause or DHCP stability.

## Review focus

- A non-peer PSK address must never erase a valid AP LINK, nor bypass firmware authentication.
- Stale KEYED across a new peer, reconnect or failed query must not publish a link.
- A disconnect or association timeout during any query invalidates all phases.
- Wrong SSID/BSSID, non-KEYED firmware status and malformed query responses fail closed.
- OPEN networks must not require a WPA-only iovar.

## Task 1: firmware-backed WPA qualification

Files: xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform/leo_wifi_sdio.c; tools/wifi-tests/association_fixture.c; tools/wifi-tests/test_qualification.py; new focused fixture tests if needed.

- [x] Add failing tests for LINK -> non-peer KEYED -> SET_SSID with actual firmware state6; assert LINK evidence survives and qualification requires the state query.
- [x] Add negative tests for firmware status0/5/7, short replies, wrong identities, disconnect/expiry in final query, stale keys across peer changes.
- [x] Run tests and record the expected red result before changing the driver.
- [x] Implement the minimal event/qualification correction; one query per worker call and no weaker identity checks.
- [x] Run full relevant SDIO/controller/network suites and ARM checks, inspect patch and obtain independent review.
- [x] Commit only verified source changes. Build/package only after integration checks; state hardware validation requirement explicitly.

## Task 2: DHCP crash and physical stutter

Keep separate: the hardware DHCP LR may map to ___udivdi3's import stub after ASLR, but runtime image slide and pointer contents are not captured. Do not replace math or relax NX as a speculative cure. Trace existing binary/rootfs identity and mappings before changing code. backboardd crashes remain unresolved and are not proven to have the same cause.

Progress: source tests and independent review complete; ARM141bindings/474relocations verified. Firmware static evidence retained. Packaging and hardware remain separate validation gates. No deletion of workspaces: user explicitly requires preservation.
