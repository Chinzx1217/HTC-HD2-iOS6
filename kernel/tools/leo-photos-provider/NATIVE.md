# Native verifier boundary

native_verifier.hpp/.cpp are an allocation-free C++11 implementation of the reviewed main-image verification primitive. They use only stdint/stddef, bounded immutable byte spans and trusted SHA1/SHA256 callbacks; no C++ runtime, STL, exception, RTTI, OSObject, service publication, TCC result or extension token is provided. The current armv7-none-eabi -O2 object has no undefined symbols. Real hashing is supplied by Darwin CommonCrypto in the host harness. A kernel adapter must bind genuine kernel crypto functions; clients must never select the callbacks or manifests.

The native result borrows immutable backing bytes. It returns the exact approved entitlement blob for a later real OSUnserializeXML/OSDictionary conversion, a verified CodeDirectory identifier, page count, and explicitly typed platform-application presence/value. It does not manufacture any absent key. Every rejection clears the entire output, including stale pointers.

It verifies the same observed thin ARM32 main images, exact image/CD/entitlement pins, identifier, UID, signature indexes, nonoverlap, CD/hash bounds, special slots and every original 4 KiB code page as the Python reference. Its XML subset deliberately accepts only the declarations/DTD/string/integer/array/dictionary/bool syntax needed by the originals, with no entity expansion or DTD loading. Unknown encodings/syntax, duplicate keys, wrong native bool/array types, depth above 16 and more than 128 simultaneously active dictionary keys reject. This is narrower than Python's general plist parser. It does not validate dylibs or the shared cache.

test_native.py builds the actual core with -Wall -Wextra -Werror and AddressSanitizer/UndefinedBehaviorSanitizer, using real crypto callbacks. It checks the five reviewed originals, independently changes every one of their 863 code pages with the signatures intact, rejects 10,000 deterministic whole-image bit mutations, and exercises format/type/pin/UID/crypto-failure/stale-output cases. It separately cross-compiles the same source for freestanding ARMv7 with exceptions/RTTI disabled and checks for undefined symbols. The host harness requires macOS/clang/CommonCrypto; that restriction does not enter the verifier core.

Run the full directory suite from the repository root:

```sh
LEO_PHOTOS_FIXTURES='/absolute/path/to/original/extracts' python3 -B -m unittest discover -s tools/leo-photos-provider -v
```

The original native Photos chain cannot be completed by substituting an entitlement-only grant. The preserved native Security loader calls AppleMobileFileIntegrity IOKit selector1 with the target audit token; it has no csops fallback. Current source's CSOPS7 entitlement body also lacks the stable credential/vnode/offset recheck pattern used by CDHASH5. Even a correctly restored read-only SecTask provider leaves original tccd's real Sandbox extension issue operation5 mandatory for Photos preflight. Its failure denies; flags0 cannot enter libsystem_sandbox's separate invalid-string path. Therefore the smallest credible complete boundary still includes authenticated live credential/page/dependency integrity, a genuine read-only SecTask interface, and genuine Sandbox+AppleMatch profile/extension enforcement. The six metadata imports plus real metaclass/service avoid the much larger full-AMFI/Samsung-PKE requirement, but are not already supplied by this core. Original assetsd/database operation and Photos remain separate runtime acceptance gates.

Evidence: private-reference/analysis/ios6-run40-photos-20261017. No native Photos, daemon, loaded policy, or runtime-integrity success is implied by these offline tests.
