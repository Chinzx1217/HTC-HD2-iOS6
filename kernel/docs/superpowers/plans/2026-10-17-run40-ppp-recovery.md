# RUN40 — PPP degradation recovery

**Goal:** Correct permanent CPU/pixelated fallback after delayed PPP completion; preserve real hardware DONE and buffer ownership. Graphics first; battery/Photos independent work remains separate until verified.

**Architecture:** Existing boot-retained staging/two outputs stay allocated. Add final completion resample at the existing100ms/poll limit. A true timeout retains quarantine and pending storage; only a subsequently observed actual PPP DONE, successful W1C acknowledgement and live graphics owner can retire that specific timeout and allow a new job. Never reset MDP, invent success, extend deadlines or overwrite pending DMA memory. Non-timeout faults stay permanently quarantined.

**Evidence:** New physical log af56b20176c100163a084bd7bb4579422e83dd60d99b584be08661bc1f230c75 in private-reference/analysis/ios6-run38-regression-20261017T120611Z. Early424DIRECT/CPU0; ten-minute snapshot2087frames/1819DIRECT/268CPU; last CPUcopy152.77ms vs direct pipeline earlier~14.8ms. PPP elapsed max366.49ms can include descheduling; ordinary log quota exhausted before fault. This proves fallback occurred, not its exact original trigger. Source proves timeout path lacks final DONE reread and quarantines forever. Reproduce both cases in actual C/C++ fixtures before modifying.

## Constraints

- Checkpoint1be0ce9 before changes; RUN38 originals/full SD backup preserved. No SD write/eject during analysis/build. New release separate, complete normal build when validated.
- No GPU/freedreno, charging GPIO/register writes or security shortcuts. Battery ACR raw format source fix from d4a98f7 remains but no calibrated SOC claim.
- Previous user battery safety conditions and no fake TCC/Sandbox grants remain binding.
- Delayed DMA/PPP is not completion of a failed user request; retire hardware only and submit a new independent frame.

## Steps

- [x] Acquire/hash new log and identify real DIRECT→CPU transition.
- [x] Commit checkpoint/plan; reproduce final-deadline preemption race and permanent post-timeout fallback with failing tests of real code.
- [x] Add bounded final DONE resample and narrowly qualified late-retirement; keep pending buffers immutable, stuck W1C/register mismatch/fatal quarantine. Tests late/before DONE, repeated timeouts, no fake completion, fatal, unknown geometry and buffer lifetimes.
- [ ] Run host regression suite, ARM RELEASE, MAGLDR validation and a long-running emulated interaction plus induced late completion on private copy if feasible. Do not claim hardware root cause proven or hardware bug resolved by VM.
- [ ] New complete build plus hashes/rollback/handoff, preserve RUN38. Report graphics correction and remaining battery/Photos explicitly; continue their actual prerequisites rather than substitute fake services.
