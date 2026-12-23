# Native HD2 Wi-Fi status pane

RUN55 redirects the existing Settings Wi-Fi row to this owned PreferenceBundle. It reports actual controller/configuration readiness, qualified association and IPv4 on the matching BSD interface. Refresh and opening the pane reacquire state; NetworkConfiguration generation is rechecked after address enumeration. Credentials and HD2WIFI.CFG contents are never read by this pane.

Network setup remains HD2WIFI.CFG. This is not IO80211/MobileWiFi compatibility, a network picker, an on/off switch or proof of Internet/RF/WPA2. There is no mutable kernel endpoint or privilege added. The driver and DHCP helper remain the tested versions from e01ff005/RUN54.

`python3 -B -m unittest discover -s tools/leo-wifi-settings -p 'test*.py' -v`

The C model tests protect missing/error/loading/association/address/generation behavior. The real ARM build is checked against original-cache imports and seven Objective-C callback modes. Mach-O uses ARM instruction mode, legacy SHA1 ad-hoc v0x20100, empty CMS and zero entitlements. Codesign strict verification is of the exact bare Mach-O, whose bytes equal the installed binary. Bundle resources have separate SHA256 records, not an Apple or modern resource-envelope signature; modern host codesign bundle discovery initially rejected that envelope scope. Native loading is a separate required test.

PSListController uses the proven retained subclass cache + reentrancy guard + super.setSpecifiers pattern. The original superclass getter autoloads its row label and must not be used as a harmless cache getter. UI stays MRC; superclass and subclass release their own arrays.
