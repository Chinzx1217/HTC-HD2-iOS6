# Run20: physical Home/Power and real backlight; battery deferred

> Use superpowers:executing-plans; existing autonomous authorization applies.

**Goal:** Deliver native Consumer physical buttons and real backlight control first, with safe read-only battery instrumentation for the required hardware baseline.
**Architecture:** A second instance of the existing IOHIDEventService owns an independent native queue. Its GPIO matrix scanner and direct GPIO94 produce only debounced physical changes; a bounded ordered private FIFO preserves press/release/double-Home. Existing touch remains separate. microP backlight and optional DS2746 measurements share the existing touch I2C lock; neither gauge calibration nor charger output is changed.
**Tech Stack:** Existing XNU C/C++, native iOS6 HID56B, GPIO shadow MMIO, QSD8x50 I2C0, GenericBooter/QEMU.
**Spec:** Latest user request: preserved copies; Home0x40, Power0x30, volume0xe9/0xea Consumer0x0c; ignore Windows/Back/Call; debounce/down/up; hardwarebacklight; honestbattery; chargingonlyafterphysicalbaseline/exactLinuxpolicy, releasebuttonsfirst.

## Global Constraints
- Desktop protected copies `/home/builder/Desktop/HD2 - BUILD CONSERVATE - run19` verified and never modified again.
- Baseline source294903d3; separate branchios6-run20-buttons-battery. No uploads; no removals; no physical card ejection.
- Linux pin52a4109e13f877d4bf97cbf03d3b640fa9cd98ce; GPIO facts from board-htcleo-keypad.c/header andgpio_hw.h; microP commands from atmega_microp.h/backlightdriver.
- Native keyboard event bodyoptions0, headeroptions0, sender0 orrealregistryID, timestampmach_absolute_time; no synthesizeddoubleclick/repeat.
- ChargerGPIO16,22,109 must not be written. Read-onlygauge must not writeconfiguration orACR.
- No physical telemetry available on this host. BatterySOC/temperature/cableclassification require packcalibration and physicalreadings; do not publishfake0%/99% orpretendQEMUmeasurementsarehardware.

## Review Focus
GPIO RMW changes only keypins; ghostmatrix/invalidread no falseup; FIFO overflow preserves alreadycapturededges; singlemetaclasswithper-instanceclientstate; I2C touch/backlight/gauge serialized; failedhardwarewrite doesnotclaimappliedbrightness.

### Task1: Buttons
Files: IOS6LeoButtons.h, IOS6LeoButtonWire.h, IOS7LeoHIDTouch.cpp, test_buttons.py.
- [x] Golden native56B down/up packet tests and whitelist; matrixpositions/directpowerOR;5msdebounce; invalidclock/read; ignoredkeys/ghosts; orderedHome down/up/down/up, FIFOwrap/full. RunRED.
- [x] Implement boundedGPIOscanner, serializer, transitionFIFO. Integrate secondHIDservice withproperConsumerpairs and56BcopyEvent.
- [x] Runhostsuite/build/bootvalidation; testHomefromapp, doubleHome, lock/wake inQEMUusingphysicalemulatedGPIOkeys. VolumeHUD waived by final user scope.

### Task2: Backlight
Files: leo_touch_transport.c/h, IOS7LeoHIDTouch.cpp exportedserializedbusaccess, IOS7LeoBacklight.cpp, test_shared_i2c.py.
- [x] Testactualtransferaddress/STOP/deadline/errors, microPcommandwhitelist andbrightnessmapping. RunREDbeforecode.
- [x] Connectbrightness/backlight-level toLinuxprotocol: BL_EN0x26, AUTO_BL_CTL0x23, LCM_BL_MANU_CTL0x22; verifybackboarddlock/wakecommands andactualQEMUblack/nonblackpanel.

### Task3: Battery baseline and release
- [ ] **Deferred by user; experimental service unregistered.** Addonlyvalidatedread-onlyDS2746status/registertelemetry andvoltage/currentconversion ifsafe; retainunknownSOC/temperature. No matchingIOPMPowerSourcewithmissingcapacity becauseUIKitwouldshow0%.
- [x] Report physical baseline/calibration unavailable; no charging implemented. Battery measurement instructions deferred by user.
- [x] Independentfinalreview, sourcecommit andlocalcomplete/updatepackages; preserveoriginalrun19. Releasebuttonsfirstwhenverified, clearlystatependingphysicaltests/batteryfeatures.

## Ledger
Preservedcopiescomplete andreadonly. NativeHIDABI verifiedinunchangedkernel/cache:40Bbodytype3 plus16Bheader. GPIO94isdirectPower, notmicroP; Endmatrix(1,2)alsoPower. Matrixdrive33,32,31; inputs42,41,40. Linuxsettle40us/poll20ms/debounce5ms. BatteryLinuxSOCiscomputed/calibratedandcontainsplaceholders: blockedfromhonestIOPMPowerSourceuntilhardwarebaseline.

## Final scope and outcome — 2026-10-14

The user explicitly deferred battery and subsequently waived volume/audio as release requirements. Completed: preserved run19 copies; native Home/down/up/double Home; GPIO94 plus matrix End Power; microP backlight; bounded MDP W1C correction; two identity-bound backlight RPC callsite fixes; 51 host tests, RELEASE, 60 booter checks, final probe47 screenshots and CRC1642/0; reversible full-rootfs delta installer. Battery instrumentation remains unregistered and charging untouched. Volume HUD, audio, physical battery baseline and new hardware verification are deferred, not completed by the checked task groups. See docs/ios6-run20-home-power-2026-10-14.md for detailed evidence and package instructions.
