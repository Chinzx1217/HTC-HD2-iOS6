# Original Accounts service — exact reversible rootfs delta

This restores the unchanged original `com.apple.accountsd.plist` to the active LaunchDaemons directory, retaining the disabled original. All34559 existing files, Apple binaries/signatures and the kernel remain unchanged. See `docs/ios6-run53-blocco-social-accounts-2026-10-22.md` for physical evidence, native negative/positive testing and limits.

The tool only accepts the exact reviewed RUN53 image and a **new local output** in an existing directory. It never installs to a device or `/Volumes`. It validates full input/output SHA256 and every old byte; records are sorted and nonoverlapping. Exclusive output creation protects an independently created competing file. Failed artifacts remain available for investigation.

```sh
python3 -B tools/leo-rootfs/accounts-service/apply.py ORIGINAL-RUN53.HFS NEW-ACCOUNTS.HFS
python3 -B tools/leo-rootfs/accounts-service/apply.py NEW-ACCOUNTS.HFS NEW-RESTORED-RUN53.HFS --inverse
```

Forward:617fc1dbb570b5d1f79869f101a40196b882bed40a8e066855cd57d215dbbfe2 →0244a7f2092fac2121ff7da1f9bbe0e9313c51493b84a2d5b8c25ba6e749d031. Inverse returns the exact original, including filesystem metadata. Both operations were executed and hashed, not merely inferred from JSON. A competing output created during input hashing is rejected and preserved byte-for-byte.

This is a functional rootfs correction. It proves recovery of the reproduced original Accounts/Social calls in native QEMU; it does not certify physical stutter elimination or Wi-Fi. Owned native test helpers and synthetic account responses are absent from the production candidate.
