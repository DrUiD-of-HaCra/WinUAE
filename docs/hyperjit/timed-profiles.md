# Timed JIT profiles and register traffic

2 January 2027 · WinUAE x64 Release based on `8db01ade` · Core i7-12700H, logical CPU 8 · 68060/FPU at maximum speed, 32-bit addressing, 16 MiB JIT, MMU and cycle-exact modes off. CPU threading and audio output were disabled. This is a host performance experiment. It does not measure real 68060 timing.

**Start with the byte-copy loop.** It accounted for 24.86% of Dhrystone samples and 33.33% of ByteLoops samples. Every execution of its translated body reloads and writes back both address registers. A direct branch continues the same loop in 96.39% and 99.32% of executions respectively. The experiment establishes coverage and the number of operations. The cost of the address-register accesses alone remains unknown.

## 1.3 · Where the emulation thread ran

[Sample counts](window-sample.csv) · [All 27 boots and 189 measured batches](window-timing.csv) · [Analysis tool](../../tools/hyperjit/window.py)

Each guest performed its usual warmup and seven checked batches. The observer waited for `warm.done` in the session directory and stopped on `timed.done`. This includes the short gaps between batches. Boot, warmup and subsequent idle time fall outside the requested window. The runner independently timed the same markers. File polling can shift either boundary by milliseconds. All ByteLoops runs reproduced the interpreter result `PASS 640 9ef5c9a1`.

Sample mode emits no profiling counters. A worker in the same process sampled the instruction pointer of the emulation thread at varying intervals with 1–3 ms sleeps. The observer shares the process affinity. The percentages below pool three boots per workload and weight each sample equally. They estimate where that thread was observed in wall time. They include possible waits, sampling bias and observer overhead. Retired instructions, hardware cycles, cache misses and time spent on other threads were unavailable.

| Location | Dhrystone, 19,539 samples | ByteLoops, 5,742 samples |
| --- | ---: | ---: |
| Copy loop | 24.86% | 33.33% |
| Compare loads and zero test | 11.58% | 29.10% |
| Compare and branch | 13.50% | 29.29% |
| Other translated bodies | 39.86% | 1.92% |
| Entry stubs and alignment | 4.02% | 0.14% |
| JIT transition code | 0.20% | 0.14% |
| CPU, memory and runtime helpers | 2.99% | 2.98% |
| Interpreter handlers and entry points | 0.40% | 0.82% |
| Events and device scheduling | 1.31% | 1.15% |
| Compiler routines | 0.02% | 0.05% |
| Other image functions | 0.51% | 0.38% |
| Outside mapped code | 0.77% | 0.70% |

Together the three byte-processing bodies account for 9,757 and 5,267 observations (49.94% and 91.73%). All translated bodies together account for 89.79% and 93.64%. No samples fell in an unassigned part of the translation cache.

The analysis checks each sample against translations already allocated at that point. It rejects overlapping or reused cache ranges. It matches guest bytes and both branch targets relative to the guest PC. The copy body is `121910c166fa` with targets +0 and +6. The compare load bodies end in `6714` or `6704`. Both feed `b20067f6` with targets −6 and +4. Native attribution uses the nearest preceding code symbol in the matching MSVC linker map, checked against the logged address of `build_comp`. Inlining, padding and shared helpers limit precision. A helper called by the interpreter counts as a helper. The table gives no inclusive call costs.

## 1.4 · Executed paths and register accesses

[Path and register counts per boot](window-traffic.csv)

Traffic mode takes two snapshots of the generated counters. The following table sums their differences over three separate boots per workload. The two incoming rows partition entries. The four outgoing rows independently partition the same entries. A direct incoming edge can also come from the code leading into the loop.

| Copy-body path | Dhrystone | ByteLoops |
| --- | ---: | ---: |
| Total entries | 5,040,001,260 | 2,142,000,006 |
| Incoming direct | 5,025,826,955 | 2,135,815,700 |
| Incoming through verified dispatch | 14,174,305 | 6,184,306 |
| Continue copying, linked branch | 4,858,161,247 | 2,127,450,435 |
| Continue copying, countdown expired | 13,839,971 | 6,149,571 |
| Terminating byte, linked branch | 167,644,710 | 8,365,410 |
| Terminating byte, countdown expired | 355,332 | 34,590 |

The analyser decodes the complete copy body with Capstone 5.0.6 at its original x64 address. It matches RIP-relative operands to the actual addresses of the emulator's register fields. It weights the common prefix by entries, each branch by its observed executions and each countdown return by its own counter. The decoder marks the destination of `SETO m8` as a read. The analyser counts the byte write after verifying the instruction. Unexpected control flow, missing bytes, bank calls or fallback execution invalidate this analysis.

- A0, A1 and D1 each have one 32-bit load and one 32-bit store per entry. A0 and A1 together account for four such accesses per iteration.
- The packed CCR gets two byte stores per entry, one from SETO and one from AH after LAHF. No X access or CCR reload appeared in the body.
- PC gets one 64-bit store per countdown return, totalling 14,195,303 and 6,184,161 stores. The verified entry stub reads PC separately. The table of register accesses covers only the body.
- The countdown itself has one read-modify-write per iteration. Guest data accesses and profiling counters are excluded from register totals.

These are executed x64 memory operands inferred from paths. Physical RAM transactions and the latency saved by removing any operand remain unmeasured. The count covers the standalone loop body. The initial byte can run in a longer predecessor block. For example, 2.8 million ByteLoops pairs per boot copy 256 bytes each and normally enter this body for the last 255 bytes. Small differences come from code inside the marker interval and boundary timing.

### Observer overhead

The same diagnostic executable ran with profiling off, sampling enabled and counters enabled. The order rotated through sample/traffic/off, traffic/off/sample and off/sample/traffic for each workload. The values are medians of three host intervals per mode. The percentages compare those medians with profiling off. Restart variation can mask the smaller differences.

| Workload | Off | Sample | Traffic |
| --- | ---: | ---: | ---: |
| Dhrystone | 17.355 s | 17.943 s (+3.39%) | 25.498 s (+46.93%) |
| ByteLoops | 5.186 s | 5.336 s (+2.90%) | 5.813 s (+12.08%) |

The separate clean Release control ran Dhrystone once at 1,897.65 DMIPS. The eight clean ByteLoops controls had a median of 538,456 pairs/s. Use uninstrumented runs for speed comparisons.

## 1.5 · Selecting an experiment

1. Keep A0 and A1 live on the linked copy self-edge. Preserve the canonical entry and restore state on every exit. Keep the countdown, event delivery, flag semantics and invalidation checks. Leave global `USE_MATCH` off.
2. Investigate deferred CCR writes only after proving which flags are overwritten. The two comparison bodies together cover 25.08% of Dhrystone samples, but only part of that work is flag handling.
3. Defer byte-order changes until a dedicated measurement isolates their cost. The present samples give no separate cost for BSWAP.

### Measuring a small change

[Replay the A/A comparison](../../tools/hyperjit/paired_noise.py) on the [original](controls.csv), [repeat](controls-repeat.csv) and [clean ByteLoops](window-timing.csv) results. Every batch in a given control uses identical code. To simulate a future within-boot test, leave batch 1 out of the comparison. Label batches 2–7 AB, BA, AB on odd boots and reverse each pair on even boots. Score each pair as `200 × (B − A) / (A + B)` using throughput. Take the median of the three pair scores within a boot, then the median over eight boots.

| Eight-boot series | Signed median | Median absolute gap | Largest absolute boot score |
| --- | ---: | ---: | ---: |
| AA02 | +0.61% | 5.00% | 16.66% |
| AA03 | −1.18% | 1.50% | 7.43% |
| AA04 | +0.16% | 0.61% | 3.35% |
| AA05 | −0.51% | 1.38% | 2.43% |
| ByteLoops BB01–BB08 | +0.58% | 0.84% | 1.49% |

**Provisional screening rule for CPU 8.** Require a median paired score of at least +3% and positive scores in at least seven of eight boots per workload. Repeat the series before accepting a speed claim. This threshold exceeds twice the largest absolute series median observed here. It is an engineering choice without a statistical power guarantee. All correctness checks remain mandatory.

The first Stage 2 task is to verify that switching paths inside one boot is safe and repeat the A/A check with that switch enabled. The replay cannot measure switching overhead. If the switch changes state, cache warmth or event delivery, use more independent paired boots and recalibrate. A single restart pair is insufficient.

## Reproduction and compatibility

Use the [baseline build and guest setup](01_baseline.md#reproduction). In a private build define `WINUAE_HYPERJIT_PROFILE` when compiling `jit/compemu_support.cpp` and pass `/MAP:<absolute-path-to-scoped.map>` to the x64 linker. Place the executable in the local `scoped` directory and the map in the session root. Keep the map with its matching binary. Example commands use fresh session names and an existing interpreter reference.

```powershell
python -B tools/hyperjit/test_controls.py
python -B tools/hyperjit/test_window.py
python -B tools/hyperjit/run.py $root off RefA --core 8 --profile-dir scoped
python -B tools/hyperjit/run.py $root profile SampleA --core 8 --profile-dir scoped --window sample
python -B tools/hyperjit/run.py $root profile TrafficA --core 8 --profile-dir scoped --window traffic --workload bytes --reference ByteRef1
python -B tools/hyperjit/window.py $root $output RefA SampleA TrafficA
python -B tools/hyperjit/paired_noise.py
```

Raw addresses, generated code, local maps and binaries stay in the private session tree. Only the aggregate tables are included here. The reducer checks guest and emulator hashes, normalised configuration, CPU affinity selection, scores and marker agreement. It requires the guest copies on the private DH0.

| Local file | SHA-256 |
| --- | --- |
| Clean WinUAE | `7bbcb7bd682a9ed9883c30f75837ffb260d9581b6b99fbc0c62ce8561a65f94a` |
| Diagnostic series | `9018ef07f845f57bb0851bd0692f47daedad7cf3e6d864a82c151422b984d695` |
| Final diagnostic check | `013b29a895bfcb04f9ece47f5f257baf136a774468712a1912b811c4efe1dda3` |
| Final default check | `ada430aeb5844c321a6d5d419af8cee9b9c9f005cd9f2b14f2a1129c391d868d` |
| Dhry | `f16bd51735bf98b51915f9d69ed2d7bafde3c67cb113bce0815f056633952843` |
| ByteLoops | `d6a0a7e757f4fbdd22e75ff1478a6c4223cd8cd4616ae70aafc95967cfdae32e` |

After the series, the edge counters were restricted to marker mode to preserve the existing whole-session profiler. Four additional compatibility boots are kept separate from the timing tables.

- XS1 sampled Dhrystone with the final code. The copy body received 1,489 of 6,249 samples.
- XT1 reproduced the ByteLoops digest and register access pattern. Its 5.843897 s observer interval was about 9.1 ms shorter than the runner interval. It counted 713,484,171 loop entries, about 0.07% below the nominal 714 million. Do not treat marker counts as exact guest iteration totals.
- XL1 retained the earlier whole-session report and the 244-byte instrumented copy body.
- XD1 passed ByteLoops without a profiler report. The first incremental build reused the diagnostic object. Recompiling the wrapper removed the profiling strings. The default executable's 24,055,296-byte raw code section differed from the clean reference in eight bytes across seven source-line constants at LEAQmr and MOVQmr expansions.
