RUN42 update: the same estimate core is now integrated into the kernel read-only telemetry service. The sanitizer harness exercises the production header, including all3888 Linux-model differential cases. Production properties explicitly say estimated/uncalibrated, remove stale estimates and keep cable/current observations separate from charger state. There is still no UIKit power-source publisher, calibrated percentage, charger control or hardware validation claim. The original offline core remains preserved for comparison.

# Read-only BB81100 battery estimate core

This isolated C++ header prepares a **software estimate** for the human-confirmed HTC HD2 BB81100, nominal1230mAh. It is not integrated with XNU or UIKit. No kernel was built or installed and no hardware or SD writes are performed by this code. There are no charger commands, GPIO writes, gauge writes, PORF clear, fake manufacturer detection, learned capacity, or full-charge decisions.

## Model and provenance

generate_tables.py imports the existing offline Linux model, verifies all four pinned source hashes, then extracts the exact stock1230mAh curve, THERMAL_600 table, nominal capacity and compensation coefficients. The generated header contains the source commit and hashes. The existing model has differential tests against the original C formula; the new core additionally compares3888 cases spanning every supported THERMAL_600 bin.

The caller must pass LEO_BATTERY_PACK_BB81100_1230 to leo_battery_reset. Other choices remain unknown. The curve is named Samsung in Linux; choosing it from the human's1230mAh pack declaration does not authenticate its cell manufacturer or actual aged capacity.

The first valid sample anchors the original load/temperature-compensated Linux KADC prediction. Later output uses only the unsigned ACR difference from that anchor, with the Linux scale625/1580mAh per count and nominal1230mAh denominator. This creates a **software offset**; no hardware counter or PORF flag is changed. Raw absolute ACR, including the unverified Linux500mAh origin, never becomes SOC.

Output contains estimated=1, calibrated=0 and fully_charged_known=0. Percentage is in0.01% units and capped at99%; current capacity is estimated mAh. This core cannot claim100%, full, thermally safe charge, measured remaining capacity or physical calibration. The initial voltage prediction remains affected by pack age, source-curve suitability, charging history and load transients.

## Runtime contract

Use one caller-owned monotonic nanosecond clock for sample time and now. Freshness and maximum accepted sample gap are explicit arguments, not charger safety values. Tests use60s freshness/120s gap as an observation policy to replay the present30s polling; those numbers are not validated hardware limits.

leo_battery_feed consumes transport result and ADC validity as well as actual readings. leo_battery_view checks live age without requiring a new sample. Consumers must gate every field on valid. Invalid output clears live capacity/current-direction/cable fields; zero in an invalid record is not a measured zero. Transient transport/unready/temperature failures hide the live estimate, with recovery allowed only while the original sample gap remains acceptable.

Saturation0/65535, a non-increasing sample time, an excessive gap, a changed identity epoch or PORF bit, or an impossible relative-counter jump latch unavailable until explicit reset. The jump envelope uses the pinned KADC3000mA model domain and one counter quantum for quantization. It rejects unsupported readings, not a charger current policy. Voltage sanity2000..20000mV and ID ADC1..2046 come from the pinned Linux sanity/ADC definitions. Thermistor bins above the supported range, including the ambiguous70°C/extended-pack branch, are rejected. temperature_model_01c is a table hypothesis and must not control a charger.

identity_epoch must come from independently verified battery/session identity or a conservative session reset. The Linux ID routine assigns temperature ADC to id_ohm and cannot supply identity. New hardware readings drift across ID ADC134..138, so there is no invented jump threshold. Raw ID changes must remain visible in telemetry; invalid ID ADC is rejected. Until reliable removal detection exists, suspected replacement or uncertain gauge power loss requires explicit reset.

Because PORF starts set and is deliberately not cleared, another reset that leaves the same flag and a plausible ACR value cannot always be identified from these registers. No algorithm can recover that lost evidence. Do not persist or silently reuse an anchor across boots, gauge resets, removal or an uncertain identity interval.

## Charge observations

direction is−1/0/+1 only while a sample is valid. Negative current means net discharge. A present cable with negative current is still discharge. charging_observed=1 requires a known-present cable, positive instantaneous current and an increasing ACR over the most recent accepted interval. A cable alone, a rising voltage alone, or one initial positive-current sample cannot set it. Zero current and missing evidence remain unknown via charging_known=0; this is not a charger enable/status register.

External supply classification and a connected-cable physical baseline are still absent in the captured log. No native charging/full assertion or hardware charging control is justified by these tests.

## Proposed native integration, after review

Keep present read-only telemetry as producer. Add a separate IOPMPowerSource subclass only after accepting the provisional model and freshness/identity policy. Native capacity accessors use mAh: publish CurrentCapacity=capacity_mah, MaxCapacity=1230, measured Voltage/signed Amperage, explicit estimated/calibration metadata, then updateStatus for client notifications. Never publish a bare percentage as mAh.

Register only after a valid estimate. On failure remove capacity/voltage/amperage/charging from both the protected power-source properties dictionary and IORegistry, set an error, and notify; merely removing IORegistry fields is insufficient because updateStatus copies the internal dictionary back. Native getter fallback for missing MaxCapacity is0%, so removal does **not** by itself prove UIKit will display unknown. Verify actual iOS6 consumer behavior before claiming an honest unavailable UI. Avoid false battery-absent reporting as an error workaround.

The current SMEM cable word is presence, not USB/AC classification or proof that external power can charge the pack. Keep ExternalChargeCapable unknown until supported. Publish IsCharging only when read-only physical observation supports it; do not synthesize Full or use temperature hypotheses for control.

## Finite capture FIFO for the existing logger

leo_battery_capture.h now implements the portable16-total-record queue, independently from SOC estimation. capture_harness.cpp and test_capture.py exercise the real header with ASan/UBSan. These remain isolated tools; production telemetry/logger integration belongs to the root agent.

Every publish call consumes one **actual completed poll**, including failures. First sample, known-cable/raw transitions, effective current direction, validity, result, status and backwards time can trigger a record. Unknown cable raw changes do not fabricate plug events; invalid-gauge current remains a distinct unknown direction. Current magnitude, voltage, ADC and ACR fluctuations are preserved when a record triggers but do not consume the finite budget by themselves.

Milestones5/30/120/600/1200/2400seconds are relative to the first actual poll, including an initially failed poll. They are checked only on actual later polls. Thus the5s milestone may be captured at the existing next30s reading; no5s sample, extra I2C read, current interpolation or synthetic timestamp is created. Multiple crossed milestones and simultaneous transitions coalesce into one actual record and reason mask.

The FIFO never reuses slots after commit: at most16 records per explicit capture session. Later triggered records increment a saturating drop count, with a separate saturation flag when the true total exceeds UINT32_MAX. Quiet polls do not inflate drops. Peek never consumes; commit accepts only the exact oldest pending sequence. Record sequence/sample/reasons are stable through retries, while peek exposes the latest drop metadata even when empty. A false peek has no sample: its zero fields must not be interpreted as a measurement.

All queue operations require caller serialization. Root wrappers can use the existing single-CPU IRQ-mask/restore conventions with bounded struct copies and barriers. No allocation, formatting, blocking, hardware reads, SD writes, threads or SOC/charger policy occur in the queue. Reset only at explicit session initialization; automatically resetting a full queue would break the finite lifetime budget.

Current IOLog battery evidence disappears after ordinary console quota. In the new log, that marker is sequence1792 at346.4955s. This FIFO lets the existing SD worker preserve later transitions through the reserved tail; root must account for at most16 additional record sectors alongside graphics/fault budgets. See CAPTURE-INTEGRATION.md for producer and worker pseudocode, drop visibility and failure semantics.

## Verification

From the worktree:

    PYTHONDONTWRITEBYTECODE=1 python3 tools/leo-battery-runtime/generate_tables.py --check
    PYTHONDONTWRITEBYTECODE=1 python3 tools/leo-battery-runtime/test_runtime.py
    PYTHONDONTWRITEBYTECODE=1 python3 tools/leo-battery-runtime/test_capture.py
    PYTHONDONTWRITEBYTECODE=1 python3 tools/leo-battery-study/test_battery_model.py

The runtime harness uses C++11 with -Wall -Wextra -Werror -fsanitize=address,undefined. Behavioral tests were first run against a no-op implementation and failed. Explicit-estimate and uint64-overflow regressions were also observed RED before correction. All builds are host tests, not ARM kernel or UIKit validation.
