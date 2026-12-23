# Finite battery capture integration pseudocode

This file describes root-owned production integration. The portable queue is implemented and host tested; the following symbols/wrappers are pseudocode, not existing kernel declarations. No native capacity or charging policy publication is proposed here.

## Producer: reuse each actual poll

Store one queue in the telemetry translation unit. Initialize it once before starting the telemetry timer. Avoid automatic reset on full/error, since this would reopen the finite budget.

    static LeoBatteryCaptureQueue battery_capture;
    // In explicit startup, before timer or consumer can run:
    leo_battery_capture_reset(&battery_capture);

After existing status/ADC decoding and timestamping, including result!=0 or valid==false:

    LeoBatteryCaptureSample sample = {};
    sample.ns = ns;                       // actual poll's monotonic time
    sample.result = result;
    sample.valid = valid ? 1U : 0U;
    sample.status = status;               // actual status attempt, not old status
    sample.voltage_mv = reading.voltageMV;
    sample.current_ma = reading.currentMA;
    sample.temp_adc = reading.temperatureADC;
    sample.id_adc = reading.idADC;
    sample.acr_raw = (uint32_t)reading.accumulatorRaw; // unsigned DS2746 ACR
    sample.cable_known = cableKnown ? 1U : 0U;
    sample.cable_raw = rawCable;
    saved_irq = mask_irqs_using_existing_UP_convention();
    publication = leo_battery_capture_publish(&battery_capture, &sample);
    memory_barrier_using_existing_convention();
    restore_irqs(saved_irq);

The existing poll must zero-initialize reading before failed/unready decoding, as it currently does. valid/result/status remain authoritative; zero invalid fields are unavailable, not measured zeros. No old measurement is copied into a failed sample. Cable presence can remain independently known on an invalid gauge sample.

Do not add gauge reads or accelerate its30s cadence. Existing1Hz cable checks already trigger immediate gauge reads when the cable word changes. Milestone triggers run on those actual samples. Queue trigger computation and copies have a fixed upper bound; keep property allocation, IOLog, formatting and all SD work outside this critical section.

## Consumer wrappers

Export peek(record*) and commit(sequence) from the same translation unit. Each wrapper masks/restores IRQ state using the same existing UP convention, calls the portable function, and applies the existing publication barrier convention. Every producer, consumer and counter read must follow this serialization contract; these plain structs are not lock-free or safe for concurrent unsynchronized access.

A peek copy is local after releasing the critical section. Only the SD worker consumes/acknowledges sequences. Sequence is1..16, so no generation/wrap ambiguity exists within a session.

## Existing SD worker, before ordinary-quota early continue

    LeoBatteryCaptureRecord record = {};
    bool pending = telemetry_capture_peek(&record);
    // record.dropped_total / dropped_saturated are valid even if !pending.
    if (pending) {
        // Format into existing bounded payload buffer, outside IRQ masking.
        count = bounded_format(payload,
          "BOOTBAT V=%u SEQ=%u WHY=%x NS=%llu RESULT=%d VALID=%u STATUS=%x "
          "MV=%u MA=%d TADC=%u IDADC=%u ACR=%u CK=%u CR=%x "
          "DROP=%u DSAT=%u readonly/no-SOC/no-charger-write",
          record.version, record.sequence, record.reasons, record.sample.ns,
          record.sample.result, record.sample.valid, record.sample.status,
          record.sample.voltage_mv, record.sample.current_ma,
          record.sample.temp_adc, record.sample.id_adc, record.sample.acr_raw,
          record.sample.cable_known, record.sample.cable_raw,
          record.dropped_total, record.dropped_saturated);
        if (count <= 0 || count >= existing_payload_capacity)
            stop_using_existing_logger_failure_path();
        if (!appendObservation(payload, count, sector))
            return;                       // no commit after failed append
        if (!telemetry_capture_commit(record.sequence))
            stop_capture_consumer_without_reappending_this_record();
    }

Run this path inside the existing worker before its ordinary-console quota skip, with no second writer/thread and no producer-side SD write. Retain existing raw-media capability checks, finite tail sector accounting and append failure behavior. At most16 capture event records can ever append in a session. Do not pop before successful append. Do not blindly retry a failed/uncertain SD write. If a commit unexpectedly fails after successful append, fail/disable this consumer explicitly to avoid duplicating a physically appended record.

## Drop visibility

Drop metadata attached to a peek is a snapshot of the current queue state; its value can advance while sequence/sample/reasons remain stable. Expose current drops and saturation through the read-only telemetry snapshot/properties outside IRQ masking. A later drop after the last queued record has been committed is still visible through an empty peek, but is not automatically durable on SD.

If root needs durable terminal drop totals, reserve and explicitly budget a bounded summary record in the existing logger. Do not claim terminal drops were persisted merely because earlier capture records include a drop field. This queue deliberately creates no extra event/sector after its16-record lifetime limit.

## Limits and verification

This capture preserves observations; it does not authenticate USB/AC classification, physical temperature or charging. Raw cable presence alone is never a charging decision. Repeated stale/invalid samples stay raw evidence and cannot fabricate sign or cable transitions.

Host tests cover raw-field preservation, first sample, ordinary quiet polls, unknown cable changes, sign/validity/transport/status transitions, finite milestones/coalescing, repeated invalid samples, peek retries, failed/stale/future acknowledgements, total16 budget despite commits, immutable pending data on overflow, saturating drops, backwards/UINT64 times, zero start time and explicit session reset.

    PYTHONDONTWRITEBYTECODE=1 python3 tools/leo-battery-runtime/test_capture.py
