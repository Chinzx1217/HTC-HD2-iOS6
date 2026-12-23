# Run21 Info/PPP Implementation Plan

> **For agentic workers:** Use superpowers:executing-plans inline; autonomous user authorization persists. Independent audit of native contracts runs separately.

**Goal:** Fix proven Info failure and ship a reversible PPP/CPU display build.
**Architecture:** Native existing userland; root-cause kernel/data correction for Info. Dedicated contiguous PPP staging/output with real done, color self-test and permanent quarantine fallback. Existing panel ownership/fatal checks/DMA fence retained.
**Tech Stack:** XNU C/C++, MDP31 MMIO, original iOS6, pinned Linux drivers, QEMU, Python host regressions.
**Spec:** docs/superpowers/specs/2026-10-14-run21-about-ppp-design.md.

## Global Constraints
Preserve originals/run20; no upload or SD eject; pinned Linux52a4109; baseline275ddc987. Battery/audio unchanged. No GPU or measured FPS claims; MDP PPP only converts final frame. Phone validation pending.

## Review Focus
- DMA noncontiguity/PA overflow: reject before kick.
- Stale/no DONE or timeout: bounded wait, retain buffers, no reuse.
- Scratch/fatal conflict: PPP never targets panel; check fatal before copy/kick.
- Cache aliases: explicit clean to PoC for source, no cached destination access after DMA starts.
- Info null/wrong type: trace original caller, fix actual producer, preserve unrelated property/error behavior.

### Task1: Preserve/reproduce Info
- [x] Copy full/update run20 to protected Desktopfolder; hash verification. Branch from sourcecommit.
- [x] Navigate Info reliably in original Preferences, acquire logs, trace native dependencies.
- [x] Add failing regression of proven cause, implement minimal correction, prove page opens.

### Task2: PPP
Files: new leo_mdp_ppp.h, new IOS6LeoPPP.cpp, pe_qsd8250_leo.c, files.arm, host test_ppp.py.
Interface: ios6leo_ppp_blit(pixels,bytes,row,format,width,height,LeoPPPIO*,const uint8_t **output) returns1 only after real PPP done and available isolatedRGB565 frame,0 CPU fallback; no caller buffer retained by DMA.
- [x] Test register recipe/fixed geometry/BGRA+RGBA pack/coefficients/physical intervals/staleack/timeout/quarantine before implementation.
- [x] Implement source staging/output scratch, provenance-matched FIR setup and conversion self-test; complete before panel copies.
- [x] Compile RELEASE, validate60booter checks, QEMU log real PPP, UI regressions; CPU override separately tested.

### Task3: Remaining responsiveness/delivery
- [x] Profile conversion/swap sample timings; implement CPU improvement only with differential/bounds tests and controlled comparison.
- [x] Independent wholechange review and fixes; full suites/diffcheck/commit.
- [x] Full/update local packages, checksums, preserved rootfs match, report limits and essential hardware A/B test instructions.

## Ledger
Preserved run20 full654MB/update2.74MB copies verified and readonly. Reference9MDPfiles+3clockfiles acquired with Gitblob verification. PPP model nearest-neighbor/synchronous and may setDONE even invalidjob; must not extrapolateHWvalidity. OriginalsourceIOSurface copyback/noncontiguous, not DMAeligible. Scratch solution trades more CPU memory copies for avoiding PPP/fatalpanel races; speedup unproven.

Progress: RELEASE PPP builds succeeded (164255,165314,165945),60booter checks. Probe50 and52 real color self-test and fullframe DONE0 confirmed; Home/wallpaper/Settings/General visible with PPP. Info remains blue-highlight hang, Preferences alive. Hosttests26abort-diag+14audit+9bbd+5existinginstaller=54; pendingfinalrerun. CPU rowreuseexactBGRA/RGBA480converted/320copied testedASan/UBSan. SeparateMacO0converter20trial benchmark: median1022000ns baseline /667500ns reuse, ratio0.653; nothardware/UISpeed/FPS. PPPwaitnowyieldsIOSleep1ms after256poll inIRQenabledworker, deadline100ms unchanged. BootCPUoverride actualATAG_CMDLINE verified inprobe53: kernel logsPPPdisabledby leo_ppp=0. Oldprobe49 inheritedlog records excluded;50+52+53 freshlogs. Ruling: no guessed clock/CGC/reset writes; conversion self-test must establish PPP function after inheriting active display clock. Retain staging/scratch forboot evenfailedmemory/selftest/timeout.

Fresh verification1939: all54existing/new tests PASS (26abort-diag,14audit,9bbd,5installer). Probe54 latestPPP kernel: nativeBGRA/RGBAselftest+DONE0, lockscreen/Home/wallpaper/Settings correct. Probe53 CPUoverride: lock/Home/Settings/fullscaling, physicalHome fromSettings, doubleHome multitasking, PowerblackandwakeLock verifiedscreens+backlight0/512. Nativeconfigd48passive: setupsuccessful, connection0, statecontainsrealQUIET atSTART+.0034s andTIMEOUT atSTART+300.0046s. Terminalstateexistsinternally, notpublished; finalnativepatchsiteauditpending. Earlysetupfailure/MIhypothesesdisproved.

Final evidence: release194404 rebuilt without temporaryIPCdiagnostics. Probe55 Info opens/scrolls/back/reopens, Home/doubleHome, Powerblack/wake and actualbacklight0/512. Probe56 SAME kernel/ROOTFS withCPUoverride: lock/unlock/Home/Settings/Info works. Nativeconfigd minimal4B call+20B hash patch reviewedindependently; realQUIET/TIMEOUT published, nofakehardware.60finaltestsPASS; ZIPupdate extracted and executedagainstactualrun20 image, generatedROOTFS+allbootfiles matchfull; originalhashunchanged. Fullfolderstaged, archive/desktopfinalvalidationpending.

Delivery complete: Desktop HD2 - RUN21 - INFO E PPP, full652505216B archive SHA256 6f08f27ea40255132f2c43ae3e338168a172fb7333e1c2723f2ac0f1a6b574b8, update2740144B SHA256 982af06492eb047564f84a6e522295411e8d2adac343c21270937ccffe120f9c. Every archived content file compared after decompression; standard Mac AppleDouble metadata validated separately. Actualupdate ZIP execution yields exactfullROOTFS+bootfiles. Protectedrun20 full/update hashesunchanged+readonly. Implementationcommit4a7c55987bda8ab2fa4c010ea7b6531438604e8f. Featurebranch and workspace retained; no upload/push/eject/removal. HardwarePPPperformance/FIR/cache validation remainsphonehandoff, notclaimedcomplete.
