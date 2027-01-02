# HyperJIT optimisation log

## 2.1 · Keep A0 and A1 live on the byte-copy self-edge

2 January 2027 · WinUAE x64 Release based on `8db01ade` · experimental build only

**Decision.** Keep the experiment disabled by default. Dhrystone cleared the threshold twice (+8.48% and +8.26%, all 16 boots positive). ByteLoops gave +2.04% and +1.77%, six of eight boots positive each time. Those shifts are comparable to the 2.08% median absolute control gap. The evidence supports a Dhrystone improvement on this configuration. It does not establish a general speed gain. Test condition-code handling separately with the copy experiment disabled. The default build's 24,055,296-byte raw PE code section matched the pre-2.1 default build byte for byte.

[Initial control and comparison, 32 boots](copy-pairs.csv) · [Independent comparison, 16 boots](copy-repeat.csv) · [Test design and selection rule](timed-profiles.md#measuring-a-small-change)

### Results

| Workload | Comparison | Median paired score | Positive boots | Median A | Median B |
| --- | --- | ---: | ---: | ---: | ---: |
| Dhrystone | A/A | +0.73% | 4/8 | 1,639.53 | 1,673.62 |
| ByteLoops | A/A | -0.45% | 4/8 | 574,659.46 | 567,914.27 |
| Dhrystone | A/B | +8.48% | 8/8 | 1,944.39 | 2,106.82 |
| ByteLoops | A/B | +2.04% | 6/8 | 611,789.52 | 627,815.32 |
| Dhrystone | A/B repeat | +8.26% | 8/8 | 1,669.61 | 1,804.44 |
| ByteLoops | A/B repeat | +1.77% | 6/8 | 474,755.84 | 491,386.15 |

Dhrystone scores are DMIPS. ByteLoops scores are copy/compare pairs per second. The last two columns summarise each path separately. The percentage uses adjacent pairs within a boot, so dividing the last two columns gives a different statistic.

All runs used the same i7-12700H host, logical CPU 8 and the same guest settings after ignoring the unique IPC description. The guest ran a maximum-speed 68060/FPU with 32-bit addressing, 128 MiB of Z3 Fast RAM and a 16 MiB JIT cache. MMU, cycle-exact execution, CPU threading and audio output were off. This experiment measured WinUAE on this host. It provides no physical 68k timing and no game frame-rate result.

### What changed

The [x64 experiment](../../jit/x86/hyperjit_copy.h) recognises exactly `12 19 10 c1 66 fa`, three contiguous guest instructions ending in a branch to the first instruction. It runs only in the terminal translation tier, with direct byte access and no special memory markers. It checks the entire first Z3 bank for the tested contiguous mapping at `0x40000000`. Unsupported configurations use the existing translation. Global `USE_MATCH` stays off.

- The canonical entry selects the original translation or the candidate. A local branch skips repeated selection on the original self-edge. Existing jump dependencies and invalidation machinery remain active.
- The candidate keeps A0 in ECX and A1 in EDX. It checks both pointers against the Z3 bounds and limits execution to a countdown slice of at most 65,536 bytes. No byte beyond the current one is fetched. Source and destination can overlap.
- Each nonzero byte updates D1 and the packed flags and pays the original countdown cost. An expired countdown commits both pointers, restores the loop PC and returns to the scheduler. The zero probe commits the pointers before handing the final iteration to the existing body. This can reread the terminating byte in ordinary RAM.
- The measured effect includes the dispatch guard, the specialised x64 sequence and the terminating-byte handoff. The results cannot assign an isolated cost to an A0 or A1 memory operand.

### Test method

The [guest probes](../../tools/hyperjit/build-copy.ps1) open one marker before warmup and one before each timed batch. An experimental hook in [filesys.cpp](../../filesys.cpp) sets the selector before the open returns. All marker I/O and logging happen outside the guest timer. The selector changes a data word without modifying live host instructions or flushing the cache. An ordinary build omits the hook. The test runner clears inherited profiling and selector variables.

Each boot includes seven timed batches. The first is excluded from pair scoring. Batches 2–7 alternate AB, BA, AB on odd boots and BA, AB, BA on even boots. A/A selects the existing body on both labels. A/B selects the candidate for B. Each pair gets the signed throughput score `200 × (B − A) / (A + B)`. The boot score is the median of three pairs. The series score is the median of eight boot scores. The [reducer](../../tools/hyperjit/copy_results.py) verifies the schedules, raw scores, binary hashes, configuration, core selection and absence of verification counters.

The [predeclared screening rule](timed-profiles.md#measuring-a-small-change) requires at least +3% and positive scores in seven of eight boots **per workload**, followed by a repeat. The two A/A controls each gave four positive scores. The largest absolute A/A boot scores were 9.54% for ByteLoops and 4.11% for Dhrystone. Frequency, temperature and background load were not held constant. The second comparison reversed workload order and used a rebuilt executable with additional compatibility and data-cache guards, explicit rel32 conversion and cold timing in verification mode. The same guest binaries ran in both series. Raw counters and the earlier sampling profiler were disabled for paired timings.

### Correctness checks

The reference interpreter, clean JIT and candidate produced `PASS 640 9ef5c9a1`. Every paired ByteLoops boot also ran 100,000 seeded overlap cases and 128 Chip RAM cases before the 640-case digest. The additional cases check state and memory independently of the digest. The checks include zero bytes, identical pointers, forward copying into an earlier address, guard bytes, lengths crossing 4 KiB boundaries, both X inputs and preservation of D1's upper bytes. All 100,000 trials vary the inputs of a fixed instruction sequence.

The [additional guest checks](../../tools/hyperjit/copy-edges.h) warmed a separate copy routine, changed its BNE to NOP, cleared the instruction cache, restored BNE and cleared it again. Each mode passed 32 calls per phase, 96 in total, including the one-byte result with NOP. The interrupt check ran 64 one-MiB copies with a vertical blank server and checked A0/A1, D0/D1, CCR and destination memory at return.

| Guest run | Calls spanning a VBlank | VBlanks while server installed |
| --- | ---: | ---: |
| J21EI, interpreter | 64 | 213 |
| J21EL, clean JIT | 13 | 35 |
| J21EV, candidate | 15 | 30 |
| J21finalEdge, rebuilt candidate | 5 | 25 |

The differing interrupt counts reflect elapsed time. The checks establish delivery and correct final state. They do not prove cycle-level interrupt timing, exact exception frames or behaviour on unmapped pages. No MMIO or bus fault was deliberately triggered. Those paths are outside the eligible Z3 range.

Verification-only counters confirmed that the candidate executed. J21V1 recorded 4,416,935 accepted entries and 1,484,514 countdown returns. J21V2 recorded 59,217,185 accepted entries and 2,426,398 countdown returns. These counts include warmup. No verification scores were pooled into the paired results.

### Code size and cold work

An eligible translation added 224 bytes including alignment in the timed builds, and 240 bytes with verification counters. The [session tables](copy-pairs.csv) record total added prefix bytes per boot and distinguish startup plus warmup from timed execution. Three QPC readings in the rebuilt verification variant measured 1.8, 1.7 and 1.8 microseconds for bank eligibility checks and prefix emission. They exclude the existing translator, guest startup and most cache management. This small sample is descriptive only.

### Reproduction

Follow the [Stage 1 setup](01_baseline.md#reproduction). Use the same private DH0, GCC objects and toolchain. Define `WINUAE_HYPERJIT_COPY` when compiling **both** `jit/compemu_support.cpp` and `filesys.cpp` in a private x64 Release build. Leave `WINUAE_HYPERJIT_PROFILE` undefined. Place that binary under `$root/copy21` and retain the original under `$root/baseline`. Use a fresh prefix for every series. The optional repeat uses the same interpreter reference and can take a different private build directory.

```powershell
& ./tools/hyperjit/build-copy.ps1 -Root $root
python -B tools/hyperjit/test_copy.py
& ./tools/hyperjit/run-copy.ps1 -Root $root -Prefix Trial -Build copy21
& ./tools/hyperjit/run-copy.ps1 -Root $root -Prefix Repeat -Build copy21 -RepeatReference TrialRef
```

| Local executable | SHA-256 |
| --- | --- |
| Clean WinUAE | `7bbcb7bd682a9ed9883c30f75837ffb260d9581b6b99fbc0c62ce8561a65f94a` |
| Initial comparison | `76e3bd3cf7018ca776a36001caab41938106a32f5290c7cae1de46fb74170e60` |
| Rebuilt comparison | `3c0a01ec14636136383fc1db80cde03f3d2e63b33ca47c7e6339bbe95bcf737a` |
| Default build check | `b57892bec0cf83cb2de08631a67b17165a8cfd39719be3e5498eea918b1434d4` |
| Dhry | `312b753976e2e7545864028e6075f379843edccfb2751c9bb459465273331290` |
| ByteLoops | `bb6c8b21f9617b77c2807568e842c6d6e38ecd6a4b99b016ad00e1e4810ecb16` |
| ByteEdges | `d2279da4338dc1caf5b2d8d43c18f846b3543f42801cf0a6c39d90cd31416a3c` |
