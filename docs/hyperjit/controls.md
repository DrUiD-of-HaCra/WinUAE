# Release controls and byte-loop validation

2 January 2027 · WinUAE x64 Release `8db01ade` · maximum-speed 68060/FPU · 32-bit addressing · MMU and cycle-exact modes off · 128 MiB Z3 Fast RAM · 16 MiB JIT except for interpreter verification.

## 1.1 · Identical Release controls

[controls.py](../../tools/hyperjit/controls.py) runs eight fresh boots per series in the order **A B B A B A A B**. Both labels select the [same Release executable and 68060 Dhrystone binary](01_baseline.md#results). Each boot has a separate IPC identifier. The runner checks both file hashes and compares the configuration after removing only the description line. Each boot includes an untimed warmup and seven checked batches of eight million iterations.

The [session table](controls.csv) includes all 112 scores. The host clock covers the interval between the two marker files, including guest setup and validation between batches. The guest clock sums the seven timed loops. Both exclude boot and warmup. The reported clock error is the signed difference (guest minus host) as a percentage of the host interval.

To compare adjacent boots, use the absolute difference divided by the mean of the two values. The four pairs are AB, BA, BA and AB. For the within-boot comparison, use samples 1–2, 3–4 and 5–6 from each session. The seventh sample still contributes to the boot median. Per series, the 24 within-boot gaps compare individual measurements. The four between-boot gaps compare medians of seven. Neither distribution is a confidence interval.

The i7-12700H ran on AC with the Balanced scheme. Windows reported logical CPU 3 as the sibling of CPU 2 and CPU 9 as the sibling of CPU 8. The benchmark process was pinned to CPU 2 throughout AA02 and CPU 8 throughout AA03. A short preliminary scan found CPU 9 relatively idle. The sessions were sequential, so host load could change between series. The separate host monitor polled Windows PDH every half second between warm and timed completion markers. Each host column is a median of available observations. Processor Frequency is the Windows-reported MHz value. Processor Performance is a percentage of nominal performance and can exceed 100. Neither directly measures retired cycles. CPU package temperature and throttling state were unavailable. The measurements do not identify a single cause of variation.

An earlier session set (AA01) stopped at boot six when the finished marker appeared between two file checks. The runner now checks the requested marker again before declaring failure. The original comparisons use two fresh complete sets (AA02 and AA03). No AA01 scores were substituted.

| Series | CPU / sibling | Median of boot medians (DMIPS) | Range (DMIPS) | Median within-boot gap | Median paired boot gap | Maximum paired boot gap |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| AA02 | 2 / 3 | 1,517.40 | 1,272.89–1,730.29 | 5.15% | 7.46% | 17.41% |
| AA03 | 8 / 9 | 1,693.65 | 1,415.11–1,776.02 | 3.17% | 5.98% | 19.38% |

AA02 contributed 340 host samples and AA03 contributed 305. The largest absolute host versus guest interval differences were 1.22% and 1.68% respectively. The median paired gaps for total host time were 8.56% and 12.39%. In AA03 the final boot fell to 1,415.11 DMIPS after seven boot medians above 1,600. Keeping that result matters. Switching cores reduced the median gap in scores but increased both the worst gap and the median gap in host time.

**Decision.** A single A/B pair cannot establish a 5% improvement here. Continue the cost profile with both workloads. Before accepting a speed change, repeat interleaved release controls in the same measurement window, inspect per-batch timing and host load, and compare the candidate with the observed variation. Four pairs per series are too few to set a reliable statistical detection threshold. No translator change was tested.

### Repeat with lower sibling load

On 2 January 2027 the test was repeated to check the effect of lower background load. The [repeat table](controls-repeat.csv) contains all 112 new scores from AA04 and AA05. Both binaries and the normalised configuration matched AA02 and AA03 across all 32 boots. The host remained on AC with the Balanced scheme. The same Windows logical processors, boot order, JIT settings, warmup and batch sizes were used. No change to WinUAE was tested.

| Series | CPU | Median sibling load | Median DMIPS | Within-boot gap | Paired boot gap | Maximum boot gap |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| AA02 original | 2 | 28.30% | 1,517.4 | 5.15% | 7.46% | 17.41% |
| AA04 repeat | 2 | 0.22% | 1,613.0 | 1.00% | 16.63% | 36.31% |
| AA03 original | 8 | 3.28% | 1,693.7 | 3.17% | 5.98% | 19.38% |
| AA05 repeat | 8 | 1.11% | 1,774.5 | 1.46% | 18.06% | 27.65% |

Each series gives equal weight to all eight boots. Sibling load and DMIPS are medians of the per-boot medians. Gap columns use the same symmetric measure as above. The repeat produced 288 host readings on CPU 2 and 266 on CPU 8. The lower sibling activity is observable. Other background load was not controlled.

**Successive samples within a boot were more consistent.** The repeat still had individual within-boot gaps as large as 23.73% on CPU 2 and 18.33% on CPU 8. Across restarts the typical gap increased on both processors. The median paired gaps for total host time were 17.63% and 19.79%. The largest absolute host versus guest interval differences were only 0.25% and 0.44%.

The Windows Processor Performance counter tracked the per-boot DMIPS medians closely (Pearson r = 0.953 over the 16 repeat boots). For example, AA041A and AA042B reported 169.23% and 127.92% of nominal performance alongside 2,329 and 1,613 DMIPS. The frequency counter reported 2,300 MHz in both. These observations cannot distinguish boost behaviour, thermal limits or scheduling effects.

**Decision.** Keep both sets of controls. Prefer repeated paired comparisons inside one boot when a candidate can be toggled safely with a fresh translation cache and matched warmup. For separate executables, retain interleaved boots, inspect the host performance counter and repeat controls in the same window. A single observed gain of 5% remains inconclusive.

## 1.2 · Independent byte loops

[byte-loops.c](../../tools/hyperjit/byte-loops.c) uses two short 68k loops. The copy sequence has bytes `1219 10c1 66fa`. The comparison loads two bytes, branches on a zero destination byte, then executes `CMP.B D0,D1` and branches back on equality. This workload does not use Dhrystone or a C library copy routine in the timed loop.

The code checks 16 lengths from 0 to 4,096, four alignment combinations, five operation and mismatch variants, and both initial values of X. A C reference checks the full destination allocation including guards, D0/D1 including preserved high bytes, both updated pointers, and XNZVC. The runner checks the guest binary hash and the result digest against the interpreter session. These are checks at loop exit. They do not cover overlapping buffers, hardware faults or asynchronous exits.

The timing run warms up for 40,000 pairs and then measures seven batches of 400,000 pairs each. One pair copies 255 nonzero bytes and a terminator, then compares the two equal strings through that terminator. Rates are complete copy-and-compare pairs per second. They include call overhead and exclude screen presentation. The interpreter only runs correctness checks.

All five boots reported `PASS 640 9ef5c9a1`. The interpreter ran with cachesize 0 and compfpu off. Each of the four JIT sessions used the clean Release build with compfpu on. The 68060 program SHA-256 was `d6a0a7e757f4fbdd22e75ff1478a6c4223cd8cd4616ae70aafc95967cfdae32e`. Rebuilding with the repository script reproduced both Amiga executables byte for byte.

| Session | Logical CPU | Median pairs/s | Guest seconds | Host seconds |
| --- | ---: | ---: | ---: | ---: |
| ByteJ1 | 2 | 487,649 | 5.790 | 5.804 |
| ByteJ2 | 2 | 488,034 | 6.199 | 6.251 |
| ByteJ3 | 8 | 517,870 | 5.506 | 5.521 |
| ByteJ4 | 8 | 420,429 | 6.600 | 6.753 |

The [raw EClock counts](byte-loops.csv) cover 28 timed batches. The similar medians on CPU 2 hide a difference in total times. Use the complete samples when comparing future versions. This probe establishes an independent correctness check and workload, with the same caution about timing variation as Dhrystone.

## Reproduce

Use the [private baseline setup](01_baseline.md#reproduction) and a fresh run prefix. The following commands run from the WinUAE source root. The [build script](../../tools/hyperjit/build-probes.ps1) now builds ByteLoops along with the Dhrystone executables. To retain an existing Dhrystone pair, the first command below builds only ByteLoops.

```powershell
m68k-amigaos-gcc -O2 -mcpu=68060 -mhard-float -mcrt=nix20 -fno-lto -Wall -Wextra -Werror tools/hyperjit/byte-loops.c -o "$root/guest/ByteLoops"
python -B tools/hyperjit/test_controls.py
python -B tools/hyperjit/controls.py $root Repeat
python -B tools/hyperjit/summarize.py $root Repeat
python -B tools/hyperjit/controls.py $root Repeat8 --core 8
python -B tools/hyperjit/summarize.py $root Repeat8
python -B tools/hyperjit/run.py $root baseline CopyRef --workload bytes --interpreter
python -B tools/hyperjit/run.py $root baseline CopyA --workload bytes --reference CopyRef
python -B tools/hyperjit/run.py $root baseline CopyB --workload bytes --reference CopyRef
python -B tools/hyperjit/run.py $root baseline CopyC --workload bytes --reference CopyRef --core 8
python -B tools/hyperjit/run.py $root baseline CopyD --workload bytes --reference CopyRef --core 8
```

The [summary script](../../tools/hyperjit/summarize.py) sends CSV to stdout and comparison diagnostics to stderr. Keep the local session directories with `control.json`, `result.json`, active settings, configuration, logs and raw measurements. Use an unused name for every run. Do not run two sessions against one DH0.
