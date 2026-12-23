# Boot chain: proven reference vs our candidates

Each element of our chain is compared with the iOS 7 reference
(`ios7-reference-forensics.md`) and labelled correct / partial / different / unknown.

| Element | Reference (MAGLDR path, PROVEN for an older kernel) | Ours, candidate A (cLK + GenericBooter, `artifacts/boot.img`) | Verdict |
|---|---|---|---|
| Bootloader | MAGLDR "AD SDDir", `startup.txt` | cLK `fastboot boot` (RAM only) | different, both legitimate |
| Entry regs | r0=0, r1=2524, r2=ATAGs, IRQ/FIQ masked by trampoline | same Linux contract from cLK | correct |
| Payload location | initrd (ATAG_INITRD2) holding UNXF frontend + LEOXNU1 container | boot.img kernel = GenericBooter, kernel/DT as Img3 inside | different |
| Display at entry | trampoline re-points DMA_P to its own RGB565 FB at 0x03839000 | GenericBooter retargets the live MDP to 0x03800000 (reconstructed) | partial: both RGB565 480×800 |
| Handoff record | `/chosen/ios7lab-leo-handoff`, 128 B, magic 'LEO1', layout in forensics §4 | same property name and size, magic 'LEOH', reconstructed layout | **different**: interoperable only with our own loader |
| Kernel physBase | 0x12B00000 | 0x20000000 (`XNU RAM plan 20000000-2e700000`) | different. The reference value is proven to work |
| Memory size | 45 MiB proven (older kernel). 054 planned 444 MiB | 231 MiB | unknown which is safe; needs hardware |
| Root | FAT file `IOS7/ROOTFS.HFS`, RO + RAM COW, `root-matching` in DT | same kernel code (shared source) | correct (mechanism) |
| SD log | `IOS7/BOOTLOG*.BIN`, written only if pre-created | same code (`BOOTLOG8.BIN` in our test docs) | correct |

## Candidate B: MAGLDR + original frontend

This would reuse the proven loader path. It needs:

1. MAGLDR installed on the test phone. That is a bootloader change. The user does it, after an explicit explanation, and it is never done automatically.
2. Our kernel adopting the original 'LEO1' handoff layout.
3. A LEOXNU1 container built around our kernel and DT.
4. The memory plan the frontend imposes, which is not yet decoded.

It stays a fallback while candidate A, which needs no bootloader change, is untested.

## Decision (M1, provisional)

1. **Touch first.** `leo-touchdiag` (cLK RAM boot) proves T0–T4 on the real panel. The reference never did.
2. **Kernel boot.** Run `artifacts/boot.img` (candidate A) as already documented in `hd2-first-boot-test.md`. Its checkpoint codes localise any failure.
3. **If A fails before XNU:** move to candidate B. If A fails inside XNU's VM setup, try the reference's proven physBase 0x12B00000 and small memory plan before anything larger.
4. **iOS 6 rootfs:** `IOS6/ROOTFS.HFS` on the FAT card, built from the verified 6.1.6 IPSW (pending decryption step).
