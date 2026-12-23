# Leo PPP staging-copy regression fixture

Run from the repository root:

```
python3 -B -m unittest discover -s tools/leo-frame-copy-tests -p 'test_*.py'
```

The fixture extracts the actual `ios6leo_ppp_blit` function from production source and compiles it with the actual `leo_mdp_ppp.h` recipe/poller. Host substitutes cover only unavailable kernel allocation, logging, cache maintenance, interrupts and MMIO. The tested source operation is `memcpy` between existing kernel mappings; the profile's `copyin` label is not the user-copy API.

ASan/UBSan check exact 614400-byte output, unmodified source/padding, staging guards, unaligned source starts, both BGRA/RGBA formats, valid padded strides through 16384, rejected extents/geometry, cache-clean/fence ordering, and real no-DONE quarantine without output publication or another kick. The contiguous source issues one memcpy; padded source retains 480 row copies. There is no memcpy failure API to invent; rejection/dead-provider/no-DONE paths cover applicable failures.

`LEO_TEST_TMPDIR` optionally selects the temporary host-build directory. No native kernel build, phone access, removable-device access or VM is performed.
