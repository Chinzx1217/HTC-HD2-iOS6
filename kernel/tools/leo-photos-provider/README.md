# Offline Photos provider verification primitive

This directory contains a portable Python reference and an allocation-free C++11 core for the **image verification** part of a local manifest authority. It does not run in XNU, publish AppleMobileFileIntegrity, answer SecTask, attach a credential, decide TCC, or issue Sandbox extensions. Native Photos remains unfixed by this directory.

The manifests approve the three original extracted images recorded by RUN37 plus the exact original AssistiveTouch daemon and SpringBoard verified in RUN42. They are a scoped local trust policy, not an Apple certificate/signature verifier. Do not generate an approval from bytes supplied by the client being authorized.

Run the self-contained rejection suite:

```sh
python3 -B -m unittest discover -s tools/leo-photos-provider -v
```

To include the proprietary original extracts without redistributing them:

```sh
LEO_PHOTOS_FIXTURES='/absolute/path/to/original/extracts' python3 -B -m unittest discover -s tools/leo-photos-provider -v
```

The fixture directory must contain MobileSlideShow, assetsd, tccd, assistivetouchd and SpringBoard with the exact SHA256 pins in approved-images.json. The two original-artifact tests are explicitly skipped when that variable is absent.

Import provider.verify_image(image_bytes, approved_manifest, uid=501). On success it returns a frozen VerifiedImage containing the verified identifier, digests, code-page count and recursively immutable entitlement metadata. Every malformed, unsupported or mismatched input raises VerificationError. Input bytes must be immutable; manifests are trusted inputs and must not be concurrently edited.

Validation bounds ARM32 Mach-O commands, a unique embedded signature, superblob indexes, nonoverlapping blobs, CD offsets/hash tables/identifier, SHA1 special slots, all 4 KiB code hashes including the final partial page, and exact full-image digest. It deliberately supports only the nonscatter CodeDirectory v0x20100 format present in these three images. Duplicate entitlement XML keys, excessive nesting, wrong native bool/array/member types and invalid UID constraints reject. Unknown formats do not fall back to success.

The original CodeDirectory identifiers are com.apple.mobileslideshow, com.apple.assetsd and com.apple.tccd. RUN37 supplies the digest/blob pins; this implementation independently verifies those bytes and their code pages. Original tccd has no entitlement blob, represented by null digest/length and an empty dictionary; assetsd gains no platform-application key. UID 501 is the scoped mobile identity: the inspected original assetsd/tccd launch plists specify mobile and the preserved passwd maps mobile to 501. These supplied UID checks are not authentication of a live caller.

**Native integration is still required.** Bind and integrate the bounded native verifier with real kernel hashing and stable input storage, authenticate exec vnode/offset and process snapshots, enforce demand-paged code and dependent executable mappings continuously, reject cs_allow_invalid/debug/injection relaxations, and attach retained immutable dictionaries to a real credential-label lifecycle. Implement the six native imports plus a real metaclass/service and the separately bounded SecTask IOKit audit-token interface. Then integrate genuine Sandbox+AppleMatch and verify native extensions/TCC/assetsd/Photos in a disposable guest. Offline success proves none of those runtime stages.

Detailed new identifier-producer disassembly, exact source lifecycle obligations and verification evidence are in private-reference/analysis/ios6-run40-photos-20261017. No proprietary executable bytes belong in this source directory.

See NATIVE.md for the native API, format limits, freestanding ARM compile and sanitizer coverage.
