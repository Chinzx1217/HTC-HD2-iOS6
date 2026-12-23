# HD2 battery profile and charging evidence plan

> For agentic workers: execute inline with systematic-debugging and test-driven-development. User already requests autonomous work and no routine approval gate.

**Goal:** Establish what can be computed honestly from existing DS2746 samples and what prevents a real percentage and charging implementation.

**Architecture:** Reproducible offline analysis tool reads existing phone logs and exact pinned Linux source. No device writes, no replacement of the delivered build, no calibrated percentage fabricated from raw ACR. Preserve the original driver and production build until pack identity and connected-cable evidence resolve the remaining inputs.

**Tech Stack:** Python, pinned HTC Linux C formulas/tables, host differential fixtures and existing XNU gauge decoder sanitizer tests.

**Spec:** Latest user requests battery percentage and charging again; earlier explicit requirements remain: exact Linux limits, measure connected-cable behavior before charging, leave charging unimplemented when uncertain. Pack label requested asynchronously.

## Constraints and review focus

- Original RUN38, physical microSD, Photos work and all originals remain unchanged.
- No GPIO charger, gauge configuration, PORF or ACR writes; no new diagnostic build.
- Board selects THERMAL_600; generic header default THERMAL_300 is not the board selection.
- Linux ID code assigns temp_adc to id_ohm with resistor conversion disabled: do not treat that as authenticated pack identity.
- PORF is set in observed samples; ACR calibration cannot be assumed from raw count.
- Cable presence is not USB/AC classification or proof of positive charging current.
- Software/model tests do not verify physical charging, pack temperature or calibrated state of charge.

## Tasks

- [x] Inspect full Linux parameter/charge state path, exact board thermal and GPIO selection, current telemetry and physical log samples.
- [x] Checkpoint this plan before source/tool changes.
- [x] Write failing offline tests for source-derived temperature and capacity hypotheses; unknown pack and PORF must remain uncalibrated.
- [x] Implement read-only log analysis, source hashes, exact stock-pack prediction formulas and explicit uncertainty. Compare model to compiled original C formula, including boundaries and malformed samples.
- [x] Run battery decoder sanitizer regressions and analyze existing phone log; separate connected-cable evidence from voltage-only trends.
- [x] Document blockers, next implementation/phone evidence needed, and commit. No charging success or new production feature claimed.

## Execution ledger

- Checkpoint50e88b0 before implementation. Seven offline tests pass, including576 differential cases against compiled original Linux KADC C; initial tests failed for missing model, then stale transport test failed and was fixed. Three preexisting decoder tests passed before the new decoder regression.
- User identifies pack BB81100,1230mAh. Selects an explicit1230mAh curve hypothesis in the offline tool, not verified manufacturer identity or calibrated ACR. No runtime percentage publication.
- Ruling: scope expands by one read-only decoder correction, justified by the primary DS2746 Rev4 datasheet Current Accumulation and Figure9: unsigned0..65535 ACR. Existing Linux-derived signed decoding fails a new real C++ fixture at32768. Correcting raw representation does not write hardware, create SOC or change charging. Existing binary/build remains untouched.
- Independent reviewer dispatch failed because the agent hit usage limits; no independent review is claimed. Root source review and actual host tests continue.

Study and safe decoder correction complete; UI percentage, calibration and charging remain explicitly pending the reported conditions. See docs/ios6-batteria-BB81100-2026-10-17.md. No diagnostic build delivered.
