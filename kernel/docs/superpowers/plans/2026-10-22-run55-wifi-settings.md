# RUN55 Wi-Fi Settings implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** Deliver completeRUN55 with verifiedRXfix and truthful nativeWiFi status in Settings.
**Architecture:** Owned PreferenceBundle on existing Settings WiFi row, using originalPSListController and immutableIORegistry NetworkConfiguration plus local IPv4. Configuration remainsHD2WIFI.CFG. Kernel reused unchanged frome01ff005.
**Tech Stack:** ARMv7ObjectiveC/MRC, freestandingC, legacySHA1adhoc, originaliOS6 frameworks, HFSclone, nativeQEMU, ZIP.
**Spec:** docs/superpowers/specs/2026-10-22-run55-wifi-settings-design.md

## Global Constraints
PreserveRUN54/originalApplecode/cache, noSDwrite/upload/GPU/audio/chargingchange. No fakeIO80211/toggle/Internetclaims. NoCFGcredentialread. Newrootfsonly, reversiblepatchandmetadata.

## Review Focus
- Missing/invalid typed state must never become connected.
- Stale IPv4 from otherinterface/generation must not be displayed.
- Native specifier reload must preserve target/lifecycle and avoid recursion.
- MH_DYLIB ARMcallbackmode/ad-hocSHA1 must load without alteringApplecode.
- Rootfs/ZIP must contain exacttestedfiles and preserve source/inverse.

### Task1: State model, native pane and owned build
**Files:** tools/leo-wifi-settings/{model.h,model.c,pane.m,NativeInterfaces.h,Root.plist,Info.plist,build.py,test_model.py}.
**Interfaces:** status model inputs onlyverifiedservice/config/worker/firmware/network/IPv4flags; outputs stableenum andsafeifname. Pane reads publicregistry/sockets only, no state mutation.
- [x] Write behavioural missing/config/error/association/IP/generation tests; observeRED.
- [x] Implement C model and MRCPSListController pane with originalselectors/cacheguard; compileARMandverifyimports/pointermode/signature.
- [x] Run modeltestsGREEN and cache/metadata ABIchecks, commitbeforeimagechanges.

### Task2: New rootfs and native verification
**Files:** owned rootfsbuilder in tools/leo-wifi-settings; privateHFSclone/delta/inverse/manifests.
**Interfaces:** exactRUN54sourceSHA, newlybuiltbundle; preservesAppleexecutables/cache and allfilesexceptSettings.plist.
- [x] Read sourceplist/metadata, clone exclusively, modify oneWiFirow and addownedbundle; preserve originalsettingsbytes.
- [x] Verify allpriorfilesexceptthedeclaredplistbyteidentical/metadatapreserved; delta/inverse roundtrip andfsckreadonly.
- [x] BootactualcandidatewithRXkernel in freshVM; navigateSettingsWiFi/Refresh onOPEN/DHCP andnoCFG, verifygenuineUI andnocapturedcrash. Independentreview andfixmaterialissues withRED/GREEN.

### Task3: CompleteRUN55 delivery
**Files:** Build e consegne/HD2 - RUN55 - WIFI E IMPOSTAZIONI, threebootfoldersplusdocs/evidence/ZIP.
**Interfaces:** exacttestedrootfs/kernel/log/startup; no newhardwareclaims.
- [x] Createfullbuildwithios6/IOS7/XNU6P, statusIT/EN, essentialboot/config instructions, rollback/handoff, checksumfile.
- [x] RereadeverycomponentandZIPmemberSHA/CRC, retainRUN54, commitreport andupdateautomation. Do notinstallwithoutseparaterequest.
