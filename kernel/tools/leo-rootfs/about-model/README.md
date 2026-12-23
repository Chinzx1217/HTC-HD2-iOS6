# Native About Model metadata (run23)

The native iOS 6 Settings code consumes an empty device-tree `model-number`,
so it takes its existing `N/A` fallback. The run22 boot image contains a
16-byte, all-zero `model-number` property. This change publishes the truthful
NUL-terminated UTF-8 data `HTC HD2` on the platform provider instead, after
clearing the inherited Apple sales-region suffix.

`AppleARMPE::start` is given the `IOPlatformExpertDevice` provider. On the Leo
board only, after `super::start` succeeds and before `registerService`, it calls
`ios6leo_publish_about_model(provider)`. The helper uses the three-argument
`setProperty` byte-data overload. `IORegistryEntry.cpp:695` copies it through
`OSData::withBytes`, producing eight bytes including the terminating NUL.
First it publishes `region-info` as one NUL byte; only on success does it
publish the eight-byte model. The helper handles a null provider and reports
allocation/publication failure.

This is a source metadata change. No executable, localization, signature,
`hw.machine`, `gIODTModelKey`, ProductType, serial, or ROOTFS bytes are patched.
The additional expected consumers found in the supplied dyld cache are
MobileGestalt's model-number accessor and ManagedConfiguration's
`_MCIOModelString`. MobileGestalt also reads `region-info` for region queries,
so clearing that key affects callers of those queries. No broader consumer
audit is claimed. This key is inherited Apple product/sales-region metadata,
not the user's locale preference; locale preferences are not changed.

## Native evidence

Original `/Applications/Preferences.app/Preferences` SHA-256:
`0c85a01e4686fb511efe851896d99477b7cec61f58d687dde80493ef55d5ef3e`.
Original run22 ROOTFS SHA-256, also verified unchanged after this work:
`f46e24a13d6f3a9ee204717ae39bb43caadf6da733ac6f34aaf8be48c43786eb`.

Observed ARMv7 native addresses in that executable:

- `AboutController._loadDeviceInformation`: Thumb entry `0x73ed`.
- `0x73fc/0x73fe`: `IOServiceMatching("IOPlatformExpertDevice")`.
- `0x7412`: `IOServiceGetMatchingService`.
- `0x7474/0x747a`: `IORegistryEntryCreateCFProperty` for `model-number`.
- `0x749e`: `CFDataGetBytePtr` (therefore an OSString property is incorrect).
- `0x74b4`: `stringWithCString:encoding:` with UTF-8 encoding value 4.
- `0x74c8`: retain the resulting model string at global `0x744a4`.
- `AboutController.specifiers`: Thumb entry `0x86c9`.
- `0x906e..0x9080`: test length and choose shared `N/A` for an empty model.
- `0x90b8`: nonempty model is formatted with `%@%@` plus MG `RegionInfo`.
- `0x90d2`: pass this value to the `ProductModel` row builder.
- `0x90ee`: separate serial row uses global `0x744a0`.

The run22 `XNU6/zImage` embeds `model-number` at property-name file offset
`0x61c070`, length 16, payload all zeros. Its `region-info` at `0x61c010` has
length 5, payload `49 50 2f 41 00` (`IP/A` and NUL). The helper clears this inherited suffix before setting the model. QEMU must
verify the requested exact Model display `HTC HD2`.

Private retained evidence, original extracted files and disassembly:
`/workspace/HD2/private-reference/analysis/ios6-run23-about-20261015/`. `evidence.json` includes measured byte ranges and offsets;
`about-specifiers.txt` and `cache-model-consumers.txt` contain static evidence.
REA MCP/CLI was unavailable, so this is explicitly ordinary Mach-O metadata,
LLVM disassembly and Capstone analysis, rather than REA evidence.

## Verification

Run from the repository root:

```sh
python3 tools/leo-rootfs/about-model/test_publication.py
```

The test compiles and exercises the actual C++98 production helper against a
property sink with the same overload signatures as this kernel. It verifies
the exact two data properties and their order, one-byte NUL region followed
by eight-byte NUL-terminated model, and preserved serial/identity/locale
values. It also checks null handling, failure at each publication and no model
write after a failed region clear. The baseline without publication failed the
two original write-dependent cases. After adding the suffix requirement, the
prior one-key helper failed three cases; the final helper passes all four. Kernel compilation and native
Settings display, scrolling, return and reopen are accepted separately in QEMU.
