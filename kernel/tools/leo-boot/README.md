# HTC HD2 boot packaging (cLK → GenericBooter → XNU)

The XNU kernel is built on macOS (`tools/build-leo.sh`). The bootloader and
`boot.img` are built in the Ubuntu 24.04 arm64 VM (`ssh hd2vm`) under
`~/hd2-boot`. This directory archives that work, so the full bootloader history
also lives with the kernel.

| Item | What |
|---|---|
| `patches/genericbooter/*.patch` | `git format-patch` of branch `xnu-hd2-leo` on top of HTC-Leo-Revival-Project/GenericBooter `e38e050` |
| `patches/devicetrees/*.patch` | branch `xnu-hd2-leo` on top of HTC-Leo-Revival-Project/DeviceTrees `ad97155` |
| `genericbooter-xnu-hd2-leo.bundle`, `devicetrees-xnu-hd2-leo.bundle` | the same commits as git bundles (they need the upstream base commit) |
| `hd2-boot.bundle` | the VM tooling repo: `scripts/` (build, converter, Img3 packer, validator, device-tree harness), `patches/`, `inputs/PROVENANCE` |

## VM layout (`~/hd2-boot`)

```
genericbooter/   HTC-Leo-Revival-Project/GenericBooter, branch xnu-hd2-leo
devicetrees/     HTC-Leo-Revival-Project/DeviceTrees,   branch xnu-hd2-leo
clk-reference/   HTC-Leo-Revival-Project/cLK @4a91b0e (read-only reference)
inputs/          mach_kernel (+ .sys) from macOS, leo_handoff.h, PROVENANCE
scripts/         build-boot.sh gb-build.sh dts2adt.py adt.py mkimg3.py
                 validate.py run-dt-harness.sh harness/ pyshim/
build/  logs/  artifacts/     generated (not committed)
```

## Rebuild

1. On macOS, build the kernel:
   ```bash
   tools/build-leo.sh release clean
   ```
2. Copy the kernel to the VM:
   ```bash
   scp xnu/BUILD/obj/RELEASE_ARM_QSD8250_LEO/mach_kernel* xnu/pexpert/pexpert/arm/leo_handoff.h hd2vm:hd2-boot/inputs/
   ```
   Then update `inputs/PROVENANCE` with the new sha256.
3. In the VM, build and validate:
   ```bash
   ssh hd2vm 'cd ~/hd2-boot && scripts/build-boot.sh'
   ```
   Output: `artifacts/boot.img`, `.sha256`, `build-manifest.json`,
   `validation-report.json`, `build.log`.

The build is reproducible: `SOURCE_DATE_EPOCH` comes from the GenericBooter
commit, and every GenericBooter build uses a fresh git worktree. Two runs give
byte-identical images.

## Restore the repositories elsewhere

```bash
git clone https://github.com/HTC-Leo-Revival-Project/GenericBooter.git && cd GenericBooter && git checkout -b xnu-hd2-leo e38e050 && git am ../patches/genericbooter/*.patch
```

Details and evidence: `docs/leo-bootloader-plan.md`, `docs/leo-build-notes.md`.
Hardware test: `docs/hd2-first-boot-test.md`.
