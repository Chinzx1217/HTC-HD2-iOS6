# HD2 Wi-Fi settings panel (iOS 6 look) — Windows build

Everything here is built on Windows: NDK clang 12 + cctools-port ld64-274.2
(`E:\Tools\xnu-win\ldbin\ld.exe`) + the author's pure-Python legacy signer
(`source\xnu-hd2\tools\leo-rootfs\audio-unavailable\legacy_sign.py`).
The phone's own dyld shared cache, read in place out of `ROOTFS.HFS`, is the
link-time "SDK"; `E:\Tools\ios-sdk\iPhoneOS9.3.sdk` is used for headers only.

Run from this folder (`IMG` = `..\..\RUN55\BOOT\ios6\ROOTFS.HFS`):

    python -I tools\dyldcache.py IMG index sdk\ios6-index.json.gz   (once; already done)
    python -I tools\build.py panel            -> out\panel\HD2WiFiSettings.bundle
    python -I tools\build.py panel --flat     (author's -undefined dynamic_lookup link)
    python -I tools\build.py author [--flat]  (author's RUN55 source, unchanged)
    python -I tools\compare.py                (against ref\HD2WiFiSettings.shipped)
    python -I tools\rootfs_patch.py plan IMG out\panel\HD2WiFiSettings.bundle out\panel\rootfs-delta
    python -I tools\rootfs_patch.py apply out\panel\rootfs-delta\ROOTFS-DELTA.json <copy of ROOTFS.HFS>

`plan` never writes to the image. `apply` patches a copy in place (for
example the one on the microSD) and is undone with `ROOTFS-INVERSE.json`.

Research aids: `tools\hfs.py` (ls/stat/cat inside the image),
`tools\dyldcache.py IMG class /Preferences PSListController`,
`tools\disasm.py IMG /Preferences PSListController setSpecifiers:`.

## Real driver build and the emulator card

    python -I tools\build.py panel --backend iokit     -> out\panel-iokit\HD2WiFiSettings.bundle
    python -I tools\rootfs_patch.py plan IMG out\panel-iokit\HD2WiFiSettings.bundle out\panel-iokit\rootfs-delta
    python -I tools\rootfs_patch.py apply  out\panel-iokit\rootfs-delta\ROOTFS-DELTA.json   ..\qemu\sd\virtual-sd.img --sd ios6/ROOTFS.HFS
    python -I tools\rootfs_patch.py verify ..\qemu\sd\virtual-sd.img out\panel-iokit\HD2WiFiSettings.bundle --sd ios6/ROOTFS.HFS
    undo: apply ROOTFS-INVERSE.json the same way

`--sd` patches ROOTFS.HFS inside the FAT32 card image through its cluster
chain and refuses while a qemu-system process runs. A delta is always made
against the RUN55 ROOTFS.HFS: to install a newer build on a card that already
has an older one, apply that older build's ROOTFS-INVERSE.json first.
`plan` also writes ROOTFS-SECTORS.bin / ROOTFS-SECTORS-INVERSE.bin (whole
512-byte sectors for a raw writer; layout in `sectors()` of rootfs_patch.py).

`src\hd2wifi_transport_iokit.c` talks to the `IOS6LeoWiFiController` service
(`HD2WiFiCommand` via IORegistryEntrySetCFProperties, `HD2WiFiStatus` /
`HD2WiFiScan` properties). The driver has no radio-off command, so the Wi-Fi
switch means: off = "disconnect" and hide the list (remembered only while
Settings runs), on = "reconnect", or "scan" if that is refused. Only open and
WPA2-PSK networks can be joined; anything else is listed with a lock and
tapping it shows an alert. Only the 32-byte PMK is sent, never the passphrase.

Other transports: write `src\hd2wifi_transport_<name>.c` implementing
`src\hd2wifi_transport.h` and build with `--backend <name>`. Add the framework
it imports from (IOKit is already listed) to `LIBS` in `tools\build.py` if needed.
