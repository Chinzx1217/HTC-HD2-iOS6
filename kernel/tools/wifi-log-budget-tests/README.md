# Finite WIFICONTROL logger budget

The production header leo_wifi_log_budget.h contains the actual pure policy used
by IOS7LeoSDLogger.cpp. It owns no producer, device, allocator or timer.

A logger lifetime permits at most31 controller data records and one quota marker.
An unchanged/zero controller sequence consumes nothing. A record is eligible only
before sector1856 (LEO_LOG_SECTORS-192), preserving the final192 sectors for the
existing fault/graphics observations. If the boundary leaves no room, the marker
is omitted. General log capacity, normal-console/trace policies, writer
capability and physical SD failure handling remain unchanged.

leo_wifi_log_next is a read-only selection. leo_wifi_log_complete acknowledges an
action only after the caller reports the corresponding successful append, using
the sector index saved before the writer increments next. A failed append leaves
data count, marker state and sequence unchanged; the same policy action remains
eligible. The existing logger's global shared-SD failure behavior still terminates
its worker; this policy adds no automatic hardware retry.

Run:

    PYTHONDONTWRITEBYTECODE=1 python3 tools/wifi-log-budget-tests/test_budget.py
    PYTHONDONTWRITEBYTECODE=1 python3 tools/wifi-tests/test_b0.py

Tests compile the actual header as C99 and the extracted actual logger block as
C++11 with -Wall -Wextra -Werror and ASan/UBSan. They cover1792/1855/1856/2048,
one million changing sequences with at most32 records, exact marker/data failure
retry semantics and a start at the final permitted sector. Existing B0 tests
retain all11-part and failed-append retry assertions for the older one-shot
BOOTWIFI block; their extraction now stops before the new controller block.

No test touches real SD, radio, socket or charger hardware.
