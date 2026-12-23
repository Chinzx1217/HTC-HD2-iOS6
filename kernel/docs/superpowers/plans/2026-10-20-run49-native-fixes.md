# RUN49 — physical RUN48 failures

Baseline103cec44,functionalRUN48baaef26f. User authorizes autonomous native fixes,optional owned userspace tweak if technically justified. No deletion/upload/eject/GPU changes. Preserve originals,full functional deliveries only.

Evidence immutable hardware-20261020T174741Z under private-reference/analysis/ios6-run49-functional-20261020. Logcf82cd66...,1881CRCvalid,physicalkernel7a67ccc... exactRUN48. WiFiPREP-16STEP6FW_VERIFIED241280/251976 after120s;bus25MHz/4bitprofileconfirmed. Noassociationattempt inthisboot. SpringBoard21,BBD13/36crashes. VolumeHIDevents actually produced/consumed;newmapping not justified. PhotoEdit runtime not present innewlog,isolatedruntime reproduction required.

- [x] Preserve physical log and verify exact installedbuild.
- [x] Reproduce fixed50usregisterwait atoperationalclock versus Linux1+3e6/rate contract;fix scoped provenclock delay,retain identification timing,alltimebound/readback/reset safety andclockrestore.
- [x] Investigate actualBBcrashes/foregroundstall;actualpartial-pagecopydestinationbugreproducedRED4/7then7/7GREEN;minimalone-tokenfix.Hardwarecausalityremainsunproved.
- [x] Reproduce Photo Edit with a real image: QEMU223 CoreImage null graphics context. Software-selector A/B in QEMU225 fails later in dyld strcmp/parseLoadCmds; no unverified CPU patch delivered. See the separate Photo Edit study.
- [x] Verify downstream volume evidence: native HID fronts exist (including RUN47 while UI was active); audio/HUD remains unresolved. No unjustified GPIO remap.
- [x] Run meaningful regressions, ARM/MAGLDR build, native emulator UI/network tests, full ZIP verification, and four-file SHA256-verified SD installation after a complete preserved backup. Hardware RF/stutter and Photo Edit remain open; no failed software-selector experiment is delivered.
