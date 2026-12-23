# USB debug serial: kernel integration (4 edits)

Apply to the work copy only after the unmodified baseline build is verified.

1. Copy `IOS6LeoUSBSerial.cpp` to
   `xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform/`.
2. `xnu/iokit/conf/files.arm`, after the IOS6LeoWiFiController line:
   `iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform/IOS6LeoUSBSerial.cpp optional iokitcpp`
3. `AppleARMPE.cpp`: declare `extern void ios6leo_register_usb_serial(IOService *platform);`
   in the LEO extern block and call `ios6leo_register_usb_serial(this);` as the
   last line of the LEO block in `start()` (after `ios6leo_publish_plain_key_state`).
4. `xnu/osfmk/console/arm/serial_console.c`, `_cnputc()`, inside the existing
   `#if BOARD_CONFIG_QSD8250_LEO` block after `ios7leo_log_putc(c);`:
   `extern void ios6leo_usb_log_putc(char); ios6leo_usb_log_putc(c);`

5. Wi-Fi commands: the file includes `leo_wifi_runtime.h` (same driver
   folder) and calls `leo_wifi_runtime_*` from `IOS6LeoWiFiController.cpp`;
   it needs that controller version (runtime scan/join) in the tree.

Wi-Fi monitor commands: `wifi` (state, network, RSSI), `wifi scan` (table is
printed when the scan ends), `wifi list`, `wifi join <ssid-hex>|#ROW open |
<pmk-hex-64> | pass <passphrase>`, `wifi disconnect`, `wifi reconnect`.

Off switch: add `leo_usb=0` to the cmdline in `XNU6P/startup.txt`.

Host side: Windows 10/11 binds usbser.sys by class (VID 1209 PID 4D32,
"USB Serial Device (COMx)"). Any baud rate. Commands: help, ver, dmesg, log
on|off, mem, ps, kill, usb, reboot.

Hardware facts used (sources):
- Core at 0xA0800000, ChipIdea register map (HtcLeoPkg hsusb.h, msm72k_udc.c).
- usb_reset order, ULPI viewport, PHY init seq 0x0C->0x31, 0x30->0x32,
  0x1D->0x0D, 0x1D->0x10 (board-htcleo.c htcleo_phy_init_seq).
- USB_HS_CLK on QSD8x50/WinCE boot chain: GLBL_CLK_ENA_2 (0xA8600220) bit 7,
  NS reg 0xA86003E8 low 12 bits 0xb41 (htcleo kernel clock-wince.c).
- Not done (left as the bootloader set them): GPIO 104 PHY 3V3 enable,
  PHY hard reset (msm_hsusb_8x50_phy_reset body not available).
