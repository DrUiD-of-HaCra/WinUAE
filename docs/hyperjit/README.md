# HyperJIT work plan

Updated 2027-01-02 · WinUAE x64 · 68060 first · base `8db01ade` on `timing/040-060-integer`

**Next action — 2.2.** Measure condition-code handling independently with the 2.1 experiment off. [Experiment 2.1](02_optimization_log.md) passed guest validation. Dhrystone improved in 16 of 16 paired boots, while ByteLoops missed the two-series threshold.

HyperJIT is an experimental branch of the WinUAE x64 JIT. The [first copy-loop experiment](02_optimization_log.md#reproduction) requires a separate build. The default build keeps the original execution path. Keep the interpreter and legacy JIT available throughout. The target is faster execution at maximum CPU speed. Keep the separate cycle-exact timing work out of these comparisons.

## Status key

| Mark | Meaning |
| --- | --- |
| 🟢 | Implemented and verified, or a check completed with evidence |
| 🟡 | In progress |
| 🔴 | Blocked until a specific obstacle is resolved |
| **X** | Dropped because further work is not worthwhile |
| ○ | Planned, work has not started |

## Completed work

- 🟢 **0.1** Build the clean x64 Release reference and map translation, dispatch, memory, flags, scheduling and invalidation. [Architecture audit](00_current_architecture.md)
- 🟢 **0.2** Verify that `USE_MATCH` is disabled and `match_states()` still calls `flush(1)`. Leave both unchanged.
- 🟢 **1.0** Build checked 68060 and x64 Dhrystone 2.1 probes. Run the existing DruidFireCLI as a separate smoke test. Add optional entry, dispatch, fallback and bank-call counters and decode the top 32 translations. [Measurements](01_baseline.md) · [15 sessions and 105 samples](dhrystone.csv) · [Tools](../../tools/hyperjit/)

The clean Release medians ranged from 1,556 to 2,239 DMIPS across five boots. The final profiler added 33–68% to paired host elapsed time. The same three byte-processing blocks accounted for about 55.5% of recorded entries in both final profiles. In the follow-up [timed profiles](timed-profiles.md), the three blocks accounted for 49.94% of Dhrystone samples and 91.73% of ByteLoops samples.

## Context and dropped work

The 28,000 native figure was recalled from memory. It has no role in the acceptance criteria. The earlier guest figure of 2,800 lacks a confirmed configuration. Use the [paired measurements](controls.md) for comparisons.

- **X** **PUSHFQ/POPFQ profiling counter.** Retired after P3 and P4 took about 102 seconds each. The lighter counter preserved the three leading sequences and took 19–25 seconds in P5 and P6. [Session data](dhrystone.csv)

## 🟢 Stage 1 · Establish the baseline and locate costs

Work down this list. Record results in [01_baseline.md](01_baseline.md) and link any additional small result tables here.

- 🟢 **1.1 · Measure run-to-run variation.** Completed 32 boots and 224 Dhrystone samples on two P-cores. Lower sibling load reduced within-boot variation. Restart variation remains high. [Report](controls.md#repeat-with-lower-sibling-load) · [Original](controls.csv) · [Repeat](controls-repeat.csv)
- 🟢 **1.2 · Establish a second workload.** Interpreter and JIT passed 640 byte-loop cases per session. Four JIT boots supplied 28 timing samples. [Test source](../../tools/hyperjit/byte-loops.c) · [Measurements](byte-loops.csv)
- 🟢 **1.3 · Measure where time goes.** Collected 25,281 timed emulation-thread samples over six boots. The byte-copy loop accounted for 24.86% in Dhrystone and 33.33% in ByteLoops. [Report](timed-profiles.md) · [Counts](window-sample.csv)
- 🟢 **1.4 · Count register traffic.** Six profiles confirmed a load and store each for A0, A1 and D1 on every standalone copy iteration. Verified the PC and CCR paths against emitted x64. [Counts](window-traffic.csv) · [Observer overhead](timed-profiles.md#observer-overhead)
- 🟢 **1.5 · Decide what to optimise.** Test linked A0/A1 first. Replayed a within-boot comparison on 40 identical-code controls. The provisional threshold is +3% with seven of eight boots positive per workload. [Method](timed-profiles.md#measuring-a-small-change) · [Timing data](window-timing.csv)

**Stage 2 entry.** Both workloads passed. A/A with the actual path selector gave median scores of +0.73% in Dhrystone and −0.45% in ByteLoops. [Controls](copy-pairs.csv)

## 🟡 Stage 2 · Test one change at a time

The initial order follows the [three observed code sequences](01_baseline.md#three-experiments-to-test-next). Record changes, measured costs and decisions in the [optimisation log](02_optimization_log.md).

- 🟢 **2.1 · Linked loop registers, experiment completed.** The opt-in A0/A1 path passed overlap, zero, page, VBlank and cache invalidation tests. [Results](02_optimization_log.md) · [Initial series](copy-pairs.csv) · [Repeat](copy-repeat.csv)
  - 🔴 **Default rollout.** Dhrystone +8.48% and +8.26%. ByteLoops +2.04% and +1.77%. Require at least +3% and seven positive boots out of eight per workload on both series, plus wider memory and exception validation before rollout.
- ○ **2.2 · Condition codes.** Test deferring flag stores after `CMP.B / BEQ` only where an overwrite is proven. Verify X, sticky Z, exceptions and both branch outcomes.
- ○ **2.3 · Byte order.** Compare MOVBE with MOV plus BSWAP for supported x64 hosts and ordinary RAM. Cover unaligned loads, bank crossings and faults.
- ○ **2.4 · Other measured costs.** Evaluate RAM access, indirect dispatch, JSR/RTS and event checks separately where the profile warrants it. Preserve MMIO ordering and interrupt delivery.
- ○ **2.5 · Application check.** Repeat accepted changes individually and together on a fixed ROLLER scene. Compare image and depth hashes, texture time, presentation and whole-frame time. Record guest and host timing separately.

### Acceptance for each experiment

Use an independent switch, off by default. Compare the same guest bytes and configuration with the switch off and on. Use uninstrumented Release builds for timing. Include a second workload, cold compilation, warm execution, cache footprint and the variation between repeats. Keep raw dumps local.

Compare the interpreter, legacy JIT and candidate at matching guest boundaries. Check registers, PC, SR/CCR, touched memory, exceptions, interrupts and relevant device effects. Save a reproducible case for any mismatch. Before rollout, include seeded random sequences for the supported subset and targeted tests of failure paths. The brief proposes 100,000 sequences as an initial target. Any unexplained difference keeps the change disabled.

## Later stages and decisions

| Stage | Work | Evidence needed to proceed |
| --- | --- | --- |
| ○ 3 | Replay hot regions ahead of time using identical guest bytes and initial state. Can start after Stage 1. | Record correctness, timing and share of application time in `03_aot_experiment.md`. A regional gain around 1.5–2× is a guide. Proceed to Tier 2 only if the expected application gain justifies it. |
| ○ 4a | Design minimal integer SSA, region selection, Fast RAM guards and fallback. | Document reconstruction and invalidation in `04_tier2_design.md`. Demonstrate correct exits before expanding coverage. |
| ○ 4b | Add register allocation, flag and endian propagation, then dispatch improvements. | Measure each pass and the combined result on several workloads. |
| ○ 5 | Test general loop patterns and SIMD. | Check aliasing, tails, boundaries, event timing and scalar fallback. |
| ○ 6 | Evaluate offline instruction rewrites. | Retain only proven rules that improve measured code. |
| ○ 7 | Explore FPU and 3D after integer execution stabilises. | Check precision, rounding, exceptions and rendering. Isolate any reduced-precision mode. |
| ○ 8 | Evaluate asynchronous compilation and persistent caching. | Measure startup and stutter. Verify relocation, cache identity, invalidation and reset. |

## Keeping this plan current

After each experiment, update the date and next action, update the status mark and append a decision below. For 🔴 record what would unblock the work. For **X** record the reason for dropping it. For 🟢 link the verification result. Include the revision, workload, result, evidence link and reason to keep, revise or drop the idea. Record failed trials as well as improvements.

| Date | Step | Decision and evidence |
| --- | --- | --- |
| 2027-01-02 | 🟢 1.0 | Keep profiling opt-in. The lighter counter preserved the leading three sequences, but its timing overhead remains substantial. [P5 and P6](01_baseline.md#observations) |
| 2027-01-02 | 🟢 1.1 | Release 8db01ade, Dhrystone. Keep both A/A series and record host load. [Evidence](controls.md) |
| 2027-01-02 | 🟢 1.2 | Release 8db01ade, byte loops. Use this checked workload alongside Dhrystone. [Evidence](byte-loops.csv) |
| 2027-01-02 | 🟢 1.1 repeat | Release 8db01ade, Dhrystone. Prefer repeated pairs within a boot when safe. Keep host performance readings alongside timing. [AA04 and AA05](controls.md#repeat-with-lower-sibling-load) |
| 2027-01-02 | 🟢 1.3 | Release 8db01ade, both workloads. Keep sampling separate from counters to avoid timing the injected code. [Samples](window-sample.csv) |
| 2027-01-02 | 🟢 1.4 | Release 8db01ade, both workloads. Linked self-edges account for 96.39% and 99.32% of copy executions. [Paths](window-traffic.csv) |
| 2027-01-02 | 🟢 1.5 | Release 8db01ade, both workloads. Keep A0/A1 first. Validate within-boot controls before a speed claim. [Decision](timed-profiles.md#measuring-a-small-change) |
| 2027-01-02 | 🟢 2.1 | Release 8db01ade, linked A0/A1. Keep the candidate opt-in. The initial ByteLoops comparison passed 6/8 boots and the repeat 6/8. [Decision and tests](02_optimization_log.md) |
