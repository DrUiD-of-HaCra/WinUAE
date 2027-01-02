# HyperJIT P0 measurements

Local experiment on 2 January 2027, based on [the audited x64 interpreter and translator](00_current_architecture.md). The measured guest is a 68060 in maximum-speed mode. No translator optimisation, USE_MATCH change or historical CPU timing calibration is included.

## Reproduction

The clean baseline came from `git checkout-index --all --prefix=<empty-directory>/` at `8db01ade4923ea87ab63cc1c5cb7fa77860c3c1f`. I used the local AROS ROM source, matching prowizard.lib, WinUAE includes and x64 libraries, NASM 2.16.03 and VS 18 Community MSBuild. See the [WinUAE dependencies](../../README.md). From od-win32 in the export, with the NASM directory on PATH and the local dependency paths set, the build steps were equivalent to the following.

```powershell
$env:CL = "/MP6 /I$deps\include /D_CRT_SECURE_NO_WARNINGS"
$env:LINK = "/LIBPATH:$lib /LIBPATH:$deps\lib\x64"
$opts = @('/p:PlatformToolset=v145','/p:Configuration=Release','/p:WindowsTargetPlatformVersion=10.0.26100.0',
          "/p:SolutionDir=$PWD\winuae_msvc15\",'/nologo','/v:minimal')
foreach ( $p in 'build68k','genlinetoscr','genblitter','gencpu','gencomp' )
{
    MSBuild "${p}_msvc\${p}_msvc.vcxproj" @opts /p:Platform=Win32
    if ( $LASTEXITCODE )
    {
        throw $p
    }
}
MSBuild winuae_msvc15\winuae_msvc.vcxproj @opts /p:Platform=x64 "/p:OutDir=$out\" /p:TargetName=winuae64 /p:PreBuildEventUseInBuild=false /p:PostBuildEventUseInBuild=false
```

For the analysis executable define `WINUAE_HYPERJIT_PROFILE` when compiling `jit/compemu_support.cpp` for x64. I prepended that define only in the disposable build copy of the wrapper. Leave it undefined for production. An analysis build also needs `WINUAE_HYPERJIT_CSV` set to a writable ASCII file path before launch. The runner sets it only for profile sessions. Use a fresh process for each measurement and exit normally to write the report.

Use a dedicated local work directory with `baseline/winuae64.exe`, `profile/winuae64.exe` and an independent writable `dh0` copy whose startup sequence executes `S:Developer-Autorun`. The runner replaces that file on this copy. Use the local Workbench 3.1 test machine with a licensed Kickstart image. The runner takes a base UAE file and the existing WinUAE IPC client via `--config` and `--ipc`. It removes other disk mounts and checks the private profile before quitting. Use a fresh alphanumeric name for each run.

```powershell
# From the repository root in an x64 developer PowerShell with Amiga GCC on PATH.
# $df is a prepared DruidFire68k 1.3.0 source and build directory.
.\tools\hyperjit\build-probes.ps1 -Root $root -DruidFire $df
python tools/hyperjit/run.py $root native N1
python tools/hyperjit/run.py $root baseline B1
python tools/hyperjit/run.py $root profile P1
python tools/hyperjit/run.py $root off O1
# Optional offline analysis with Capstone 5.0.6 installed in the Python environment.
python tools/hyperjit/decode.py "$root/P1/hot.csv"
```

The x64 debug disassembly hooks in this tree are conditional on other builds. The offline decoder reads snapshots without changing the release executable. Its x64 offsets are relative to the body start, including the counter. Branch displacements reflect the snapshot at compilation, before any subsequent relinking.

## Workload and clocks

DruidFireCLI supports `DruidFireCLI --test "Dhrystone 2.1"`. The local CLI SHA-256 is `3d0ffdbd8da20de3a7367bcf1b24563a578238c98627556f3f05906f1d4ead54`. Its documented unit is DMIPS (iterations per second divided by 1757). The author clarified that 28,000 was a rough recollection of native performance. The earlier 2,800 guest result lacks a confirmed binary and configuration. Use the measured runs for comparisons.

The [probe](../../tools/hyperjit/dhry-main.c) calls DruidFire 1.3.0's checked `dhry_run` with a separate `dhry_2.c` translation unit. The input archive SHA-256 is checked by [build-probes.ps1](../../tools/hyperjit/build-probes.ps1). Separate compilation, no LTO and no procedure inlining were used on both targets. The Amiga build uses GCC 16.2, 68060 hard float, -O2 and nix20. The MSVC build uses /O2 /Ob0 /Oi- and the Windows CRT. The original C procedures trigger MSVC C4716 warnings for unused implicit return values. ABI, libc and compiler differences remain.

Each process runs a 10% warmup and seven checked batches, 8 million iterations each on AmigaOS or 80 million on Windows. The benchmark checks final scalars, arrays, record fields and strings before accepting each batch. Independent host marker polling measures all seven batches together including setup and validation. A two-millisecond polling interval and guest file I/O limit precision. Guest timings use ReadEClock and native timings use QueryPerformanceCounter. The guest profile is AGA with RTG available, 2 MiB Chip, 128 MiB Z3, 32-bit addressing, 68060/FPU, 16 MiB JIT, CPU speed max, CPU threading, MMU, cycle-exact modes and sound disabled. The benchmark does no screen presentation. The log confirmed MMU=0. IPC returned 404 for mmu_model.

Process affinity was restricted to logical CPU 2 after launch. This also pins emulator helper threads. SMT sibling load, temperatures, clock changes, background work and power limits were uncontrolled. Startup includes boot and warmup. No separate compilation time, PMU data or retired guest instruction counts are available.

## Profile scope

- The [instrumentation](../../jit/x86/hyperjit_profile.h) is compiled out by default. It records the first 32,768 translated bodies, retains a separate record across recompilations and reports the top 32 by dynamic entries. Each record captures up to 128 contiguous guest bytes through the last opcode word and up to 768 x64 bytes. Extension words of the last instruction can be absent. The snapshot is intended for ordinary RAM code. `insns` is the input history length. `x64_size` covers the generated body before the verified entry stub.
- `entries` counts translated body entries. `dispatch` counts successful non-direct PC checks. `direct` is their difference. Neither cache misses nor countdown-only interpreter stubs count as body executions. `fallback` counts calls to interpreter opcode handlers inside generated code. `bank` counts the two instrumented x64 indirect memory-bank call sites. Other helpers are outside this metric.
- Each count uses a single-writer 64-bit load, LEA and store with saved RAX and RCX. Profiling covers boot, warmup, measurement and shutdown. It changes code layout and timing. A share of entries cannot be interpreted as a share of host CPU time. The CSV includes guest and host code and process addresses. Keep it local.

## Results

[Seven individual scores per session, clocks and configuration hashes](dhrystone.csv). The local artifacts are under `SDL12-RTG/build/hyperjit/<session>`. Each guest boot used a unique IPC identifier, so config hashes differ. The final analysis executable lives in `profileFast` (pass `--profile-dir profileFast`). P3/P4 and O3/O4 used an earlier diagnostic executable.

| Session | Build | Median DMIPS | Range | Host seconds for seven batches |
| --- | --- | ---: | ---: | ---: |
| B5 | Clean Release | 2,239.05 | 1,847.29–2,301.67 | 14.689 |
| P5 | Counters on | 1,288.60 | 1,272.10–1,301.84 | 24.734 |
| O5 | Same binary, counters off | 1,727.98 | 1,660.57–1,734.88 | 18.638 |
| P6 | Counters on | 1,667.04 | 1,629.53–1,720.02 | 19.098 |
| B6 | Clean Release | 2,233.10 | 2,138.67–2,264.80 | 14.377 |
| N6 | Native x64 | 24,487.79 | 22,579.36–25,108.27 | 13.117 |
| L7 | Final source, profile macro absent | 1,612.07 | 1,508.39–1,613.94 | 19.988 |

The two paired host elapsed times increased by **68.4%** (P5 vs B5) and **32.8%** (P6 vs B6). The earlier PUSHFQ/POPFQ implementation took 101.69 and 101.90 seconds. P5/P6 preserved the same three leading opcode sequences and counts. Use release builds for throughput. Clean baseline medians across B2–B6 ranged from 1,555.72 to 2,239.05. O5 and L7 were also slower than B5/B6. The current noise prevents a small regression or speedup claim. The B6 guest clock summed to 14.358 seconds against 14.377 host seconds. The different iteration counts make direct guest/native elapsed-time comparisons meaningless.

The rebuilt default executable also ran the existing DruidFireCLI 1.2.0 build 121, compiled for 68020, with `--test 1`. Its single unpinned run reported OK, 17,279,500 iterations in 5.0112535 seconds and 1,962.51524 DMIPS. It is a smoke test.

| Local binary | SHA-256 |
| --- | --- |
| Clean WinUAE | `7bbcb7bd682a9ed9883c30f75837ffb260d9581b6b99fbc0c62ce8561a65f94a` |
| Final analysis WinUAE | `8634d8517332456bc87a94ca9fc628fe91cf735586dacc48cae347f1af436d1a` |
| Final default WinUAE | `e8ba1f3982637482d590ac1a4898c4e0b2f08aba2ac631cb5389dda6bdfe17ee` |
| Earlier PUSHFQ analysis | `64c5fdf89ba8d407447e634509ee335e714dcef547f3eeba4f6ed15ed399ae74` |
| 68060 Dhry | `f16bd51735bf98b51915f9d69ed2d7bafde3c67cb113bce0815f056633952843` |
| x64 Dhry.exe | `f055845466d8d8822ed61c2033976681b01a85695a675e27abd3a0f3d14b3c4f` |

The clean and final default WinUAE PE .text sections had the same size. Eight bytes differed in six immediates matching the changed source line numbers of LEAQmr and MOVQmr expansions. Rebuilding the benchmark reproduced the guest file hash and the native .text hash. The native PE file hash changed. B1 had unsupported guest printf formatting and P2 counted no entries, so both were discarded. The runner now rejects missing or inconsistent data.

## Observations

| Profile | Translations | Entries | Dispatch | Direct | Opcode fallback | Bank calls |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| P5 | 12,055 | 7,048,707,755 | 2,080,278,582 | 4,968,429,173 | 128,864,991 | 20,559,736 |
| P6 | 11,973 | 7,057,257,157 | 2,091,740,008 | 4,965,517,149 | 142,067,361 | 17,273,134 |

Both snapshots had 32 rows plus totals, no skipped translations and consistent direct/dispatch sums. The three leading sequences accounted for 55.60% and 55.53% of all recorded entries. P5 includes a STOP fallback outside the three leading blocks. Boot and idle activity matter. Absolute PCs may differ across sessions.

## Three experiments to test next

1. **Register traffic at a linked byte-copy loop.** P5 PC `4013f922`, 1,704,000,475 entries, 1,698,988,439 direct. `MOVE.B (A1)+,D1 / MOVE.B D1,(A0)+ / BNE.S` emits `mov cl,[r15+rax]`, a partial D1 merge, `test bl,bl`, a store, pointer updates, RIP-relative register stores, countdown and `jns` back to the entry. First measure dynamic writebacks and reloads. Then compare a guarded self-edge retaining A0/A1 with the unchanged path, including exit state, null bytes, overlap, interrupts and page boundaries. Keep USE_MATCH off.
2. **Flag stores after a comparison.** P5 PC `4013f8fe`, 1,136,000,475 entries. `CMP.B D0,D1 / BEQ.S` emits `cmp cl,al / jne` followed by LAHF, SETO and stores on the exits. Compare a version delaying CCR materialization only across a proven overwrite with the existing sequence. Test all flag inputs, especially X, the early exit and countdown expiry. A branch consuming Z does not make the remaining flags dead.
3. **Endian conversion on stack loads.** P5 PC `4013e63c`, 113,599,995 entries. `ADDQ.L #8,A7 / CMP.L $3e(A7),D0 / BNE.S` uses `lea ecx,[rax+0x46] / mov ecx,[r15+rcx] / bswap ecx`. Compare MOVBE against MOV plus BSWAP on supported hosts for ordinary RAM. Include aligned and unaligned reads, bank boundaries and exception paths. Keep the existing special-bank path.

The [follow-up controls and byte-loop tests](controls.md) measure reference variability and verify the independent workload. The [timed profiles and register traffic](timed-profiles.md) isolate the benchmark window and quantify copy-loop paths. These measurements establish the next test candidate. No speedup has been demonstrated.
