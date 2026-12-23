# Private HTC Leo WLAN inputs and local network configuration

`payload.py` verifies the exact historical CyanogenMod Leo firmware SHA256 and the pinned HTC Linux633-byte board table before emitting a private C payload. The only new NVRAM line is an explicit locally administered unicast MAC. `--identity` creates it exclusively once and reuses it exactly; invalid existing identity is rejected. It is port configuration, not a measured factory address. Calibration/RF entries retain their exact bytes/order. No firmware redistribution rights or Apple signature claim are inferred.

The prepared private identity and payload manifest are in `private-reference/analysis/ios6-run43-wifi-payload-20261019`. Never regenerate the identity just to rebuild. Keep the generated firmware outside public repositories/uploads. Generation does not transfer or boot the image or prove a network connection.

`configure.py --ssid 'YOUR NETWORK' --output /chosen/path/HD2WIFI.CFG` prompts for the WPA2 passphrase locally through getpass. It derives PMK with PBKDF2-HMAC-SHA1/4096 and stores only SSID_HEX, SECURITY and PMK_HEX. The PMK remains a network credential: it is not encrypted. Neither password nor PMK is printed or placed in command-line arguments. Existing output is never overwritten. `--ssid-hex` supports exact SSID bytes; `--open` is an explicit separate choice with no key.

The native reader consumes only the root SFN `HD2WIFI.CFG`; missing/empty configuration means no join, never selection of an arbitrary open network. The current work is an integration prerequisite; no working physical WLAN, native Settings UI, DHCP or connectivity is claimed by these tools. Copying actual configuration to the phone remains a later delivery step after driver integration.

Tests: `python3 tools/leo-wifi-payload/test_payload.py` and `python3 tools/leo-wifi-payload/test_configure.py`. First uses the preserved private pinned input files (no download); second exercises WPA2 test vector, exact byte SSID, explicit OPEN, malformed inputs and exclusive output creation.
