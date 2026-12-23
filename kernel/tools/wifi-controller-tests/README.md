# Actual native Wi-Fi controller host harness

Run `python3 tools/wifi-controller-tests/run.py --mutations` on this ARM64 Mac.
The harness includes the actual IOS6LeoWiFiController.cpp directly and compiles
the actual leo_wifi_config.c and fat_locator.c as C. There is no copied controller
state machine or config parser. Existing synthetic FAT fixture constructors are
reused from wifi-config-tests/config_test.cpp; their renamed main is not run.

Clang VFS maps only IOS6LeoWiFiPayload.inc to an explicit four-byte TEST image,
six-byte TEST NVRAM and declared synthetic LAA. This overrides a private header
whether it exists or not; proprietary firmware never enters these binaries.
A second build forces the controller's __has_include probe false. IOKit,
thread/time, registry, mapping, backend transport and BSD adapter APIs are host
mocks. No hardware, real SD media, firmware transfer or RF is accessed.

The27 isolated cases cover missing/empty/malformed real FAT config with BSD
already ready; BSD timeout; stop before and after readiness and during wait;
absent payload; partial mapping; real controller handling of failed/partial
backend opens, failed adapter/name and poisoned poll; explicit OPEN/WPA2 config
forwarding; pending association before administrative data enable; copied RX;
nonblocking TryLock backpressure; registration EALREADY; typed numeric snapshot/null/wrap handling; thread start failure;
worker retain after caller release; stop-adapter before close-session; and
complete mocked object/lock/allocation cleanup. Scratch/session frees assert
zeroed bytes. The adapter mocks reenter enable/disable and assert no backend
lock around every RX/link/name/start/stop/credit callout.

NetworkConfiguration is checked as one dictionary publication with exactly
Version(OSNumber32), Ready(OSBoolean), AssociationQualified(OSBoolean),
InterfaceName(OSString) and Generation(OSNumber64). Previous retained snapshots
stay immutable. Allocation/set/property failures remove stale snapshots and can
retry without advancing generation. Publication and console output exclude
SSID/PMK/password fields. The mock logs use a deliberate synthetic PMK only.

Six optional negative controls map test-only mutated controller copies through
VFS and require the harness to fail: bypass CFG, bypass stop, incorrect retry,
wrong property type, missing worker retain and a lock held across callouts.
The actual production source is checked unchanged across mutation execution.
The final .build/TEST-RESULT.json records the production SHA and scope.

ASan/UBSan validate host execution and bounds under these fixtures. Backend
transport, radio association/key completion, native kernel scheduling, concurrent
stop races, actual IOKit matching/SD publication, BSD asynchronous detach and
real networking are not proved by this harness. Those require the separate
actual transport/BSD tests and physical native execution. Assertions around
mocked callouts are evidence of controller ordering, never evidence of RF or
handset connectivity.
