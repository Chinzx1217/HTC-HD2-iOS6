# InterfaceNamer publication fix (run21)

Original run20 configd499.5 is SHA25679ba13d65b96a0d884abccfdfec707c49ff34ad0f032851bca43a747d0ae0e0d. Version-bound, same-length patch; no modified Apple signature is represented as genuine.

Passive probe48 captured Preferences main thread blocked in SCNetworkInterfaceCopyAll -> SCDynamicStoreNotifyWait, awaiting Plugin:InterfaceNamer. The actual configd private dictionary had *START*, *QUIET* at START+0.003387s, and *TIMEOUT* at START+300.004578s. Its timer and notifications existed, but S_connect was null. InterfaceNamer's no-network-stack branch returned without updateStore. Probe54 ASL independently recorded the matching native error. This disproved earlier MobileInstallation/no-timer hypotheses.

Measured native code: quietCallback at0xf294; S_connect load0xf2fa and CBNZ0xf2fc; no-stack SCLog BLX0xf30c ->ARMstub0x24b94, followed by stack-cookie check/return. Replace only that4-byte call with Thumb BL0x1037c, the existing void updateStore function. It creates the Plugin:InterfaceNamer key, reads existing S_state0x28568, calls SCDynamicStoreSetValue0x103c2 ->stub0x24b84, releases the key and returns. It does not use incoming r0-r2. Registers, LR/Thumb state, stack and all other paths are retained. The repetitive missing-stack error log at this site becomes publication of actual state; no interface, MAC, serial, QUIET or TIMEOUT is invented.

File offset0xe30c:15f042ec ->01f036f8. Refresh only code-page14's SHA1. Signature remains existing ad hoc flags2, CodeDirectory0x20100, SHA1,4KiBpages; requirements/entitlements/emptyCMS unchanged. Expected patched SHA256b4634745297637cbfcea81ad0cff37ae6ca7557ba902a68755ff38411a206c23. Input SHA and original instruction mandatory; reapplication refused. Regression checks every changed byte, code/special hashes, protected slots, branch target and codesign --verify --strict.

build_rootfs.py reads the pinned run20 HFSX catalog, copies the entire image into a new exclusive file, applies only this call and its20-byte digest to the configd fork, and reads it back. No original/catalog/journal metadata is rewritten. rootfs-configd-delta.json carries absolute HFS offsets and before/after bytes. Reversal is the inverse delta or the untouched run20 image.

Probe55, using the release kernel and this ROOTFS, opens original About, scrolls, returns and reopens without Preferences exit. Hardware confirmation remains pending. Apple public configd453.19 source is explanatory reference; actual499.5 native disassembly and passive runtime data determine this patch.
