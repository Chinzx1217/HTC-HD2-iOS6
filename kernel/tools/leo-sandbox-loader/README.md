# Exact Sandbox/AppleMatch offline relocation

This is a bounded relocation and C embedding tool for the genuine preserved donor. It performs no native execution, policy registration, permission grant or extension issuance. Native Photos remains a separate runtime acceptance gate.

## Inputs and exact coverage

The packaged approved-manifest.json is SHA256-pinned in loader.py. It approves the original11821056-byte donor SHA256 ec4787ac012567f9c10ba2d5ab611058545bce7e17cd95ef310eba94bfca9b78, all465 Sandbox and9 AppleMatch local relocation records, expected old words, target owners and named imports. No original binary bytes are committed here. All154 Sandbox import slots,5 AppleMatch import slots and105 populated Sandbox hooks require relocation coverage. The three Sandbox kernel references outside the import table are included.

The tool explicitly rebases LC_SEGMENT.vmaddr, section.addr and kmod_info.address as format metadata, reported separately from local relocation records. The latter address fields have no local records in the originals: Sandbox+0x991c and AppleMatch+0x20a8. COMMON/BSS are zeroed by section type. Other bytes remain unchanged except declared fixes. Segment protection descriptors retain TEXT RX and DATA/BSS RW.

At Sandbox+0x911c and AppleMatch+0x2000, the donor aliases memcpy/memmove to one address while the current kernel splits them. The manifest explicitly selects the genuine current _memmove symbol and preserves both original alias names. Current xnu/bsd/dev/arm/memmove.c calls bcopy(src,dst,len) and returns dst; xnu/osfmk/arm/bcopy.s handles overlap. Other ambiguous aliases reject. Four current data imports live in legitimate zero-fill storage; those bind virtual data rather than nonexistent file bytes. All140 named kernel sites resolve in the preserved RUN38 symbol image. This does not prove the full private ABI.

## API and native embedding

The caller independently approves the kernel-symbol Mach-O SHA256; merely hashing an untrusted input is not approval. prepare_bundle(donor_bytes,kernel_symbol_bytes,approved_kernel_sha256,{'Sandbox':actual_base,'AppleMatch':actual_base}) returns a frozen Bundle with owned immutable memory images, all relocation/format patches and exact bindings. Bases must be distinct, page aligned and outside kernel segments. Every missing, wrong-kind, ambiguous or changed binding rejects without a partial Bundle. The Python policy argument is trusted authority configuration for controlled tests; the CLI always uses the packaged pinned policy.

render_c(bundle) returns C11 byte arrays plus segment/kmod/start/stop/initializer/finalizer descriptors. leo_sb_generated_start_order initializes AppleMatch before Sandbox. leo_sb_generated_bindings_match() compares actual linked symbol addresses against first-pass addresses and returns0 on mismatch. It performs no allocation/start/registration. verify_link_bindings(bundle,final_kernel_symbols,approved_final_sha256) is the mandatory second-pass offline check: every bound symbol address must remain exact, and final kernel segments must not collide with module allocations.

CLI output is JSON, or C with --emit-c; the tool itself writes no payload file:

```
python3 -B tools/leo-sandbox-loader/loader.py --donor ORIGINAL_DONOR --kernel-symbols BUILT_MACH_KERNEL_SYS --approved-kernel-sha256 APPROVED_DIGEST --sandbox-base ACTUALLY_ALLOCATED_VA --applematch-base ACTUALLY_ALLOCATED_VA
```

The real preserved RUN38 image correctly rejects because it lacks the source provider. No guessed-address fallback exists. The new kernel must supply the six actual function exports plus addressable actual metaclass-pointer global listed in PROVIDER. The cleanup ABI is count in r0, table in r1. Generated donor bytes belong only in a private experiment, not a source commit.

## Remaining native delivery requirements

A native experimental loader must reserve and retain the exact whole-module virtual ranges, verify final-linked addresses before starting anything, copy images, apply each segment's protections and synchronize the ARM instruction cache. It must retain pages and metadata throughout policy/profile/extension lifetimes. Another allocation address cannot use the same embedding. Prepare dependencies before initializers; start genuine AppleMatch before Sandbox, preserving genuine C++/kmod lifecycle and avoiding duplicate constructors. Do not unload or free pages while callbacks or extensions remain live. This directory supplies descriptors, not that native allocation/lifecycle implementation.

Source authority readiness must require real MAC credential labels and retained immutable metadata, actual matching service/metaclass, enforced main/dependency code pages and forbidden debug/CS/injection relaxation. Its initializer must fail until those conditions operate. Ordinary absence remains absence; a present invalid protected identity remains an error. Native Security selected audit tokens and native Sandbox extension operations remain genuine.

The current335-slot/0x53c MAC ops layout has105 active entries and no active reserved slots. Checked ucred.cr_label+0x6c, label slots, pshminfo.name+0x1c, pseminfo.name+0x14, vnode_attr mode setup and inspected VM wire/unwire/copyout argument layouts match. Most callback/private-object contracts remain uncertified; report(bundle) explicitly records that limit. Isolated native profile-deny, extension issue/consume/revoke, vnode-deny and original daemon/Photos tests are required. Excluded full AMFI/crypto has a proven withAddressRange64-to32 ABI mismatch; this tool binds neither module.

## Verification

```
LEO_SANDBOX_DONOR='/absolute/private/kernelcache.n88.macho' LEO_SANDBOX_KERNEL='/absolute/private/mach_kernel.sys' python3 -B -m unittest discover -s tools/leo-sandbox-loader -v
```

The16 tests cover literal relocation words, Thumb/data distinctions, malformed extents, missing/wrong-kind/ambiguous symbols, altered/omitted/duplicate records, hook/initializer coverage, BSS, uncovered kmod address fields, segment descriptors, mapping overlap/overflow, final-link address/mapping changes, dependency order, freestanding ARM C compilation and real host-linked mismatch rejection. Original-enabled tests verify all474 records/all105 active hooks, the three out-of-table references, and every otherwise unchanged output byte. Positive relocation uses an explicitly synthetic symbol-only kernel and proves no live provider or kernel ABI. The real preserved kernel separately refuses the absent provider.

Evidence comes from bounded ordinary Mach-O parsing and preserved run31/run39 audits, not REA Evidence; REA tools/CLI were unavailable. No donor code or native policy was executed, and no SD/rootfs was written.

## Explicit ARM scalar compatibility

The optional Python argument `compatibility='armv7-no-kernel-neon-v1'` is restricted to the exact packaged donor. It replaces one NEON zero initialization with four scalar STR instructions in verified unused RX header padding, preserving all integer registers, flags, LR, SP and the sixteen output bytes. The now unused vector register state is not reproduced. The enclosing function has no other use of that state. This is required because this kernel cannot execute NEON instructions in supervisor mode.

The original donor stays immutable. Five changed words (20 bytes) in the owned Sandbox image are separately reported as `compatibility_patches`; all 474 relocation records and policy checks are preserved. AppleMatch is unchanged. Unexpected initialization bytes, occupied padding, overlapping sections/relocations or incompatible segment permissions reject. Default preparation does not apply the transform. Native payload hashes cover the transformed bytes. This is a local compatibility port, not an Apple signature or a new authorization grant. Runtime equivalence and actual Photos access remain required acceptance tests.
