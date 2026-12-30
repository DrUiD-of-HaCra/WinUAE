# 68040 and 68060 timing in the non-MMU CE interpreter

This branch estimates guest CPU time when WinUAE runs with a selected clock and cycle-exact (CE) emulation. The first experiment isolates a clock scaling problem on the 68040. Later commits add instruction and memory timing estimates. Each comparison below names the revisions it measures. The measurements cover emulation only. Physical 68040 and 68060 timings remain unverified.

## Clock scaling

The same cached 68040 ADD loop took about 19 ms at both 25 and 50 MHz on [the upstream baseline](https://github.com/tonioni/WinUAE/commit/3268f9864e405e4286c5cd1b5a5ae0e9dae4a684). With [the clock change](https://github.com/DrUiD-of-HaCra/WinUAE/commit/1da75e1075159b61b03b62536254d81881039da0), doubling the configured frequency approximately halved the guest time. The default profile retains the previous fallback when no clock is specified.

| 68040 setting | ADD baseline (ms) | ADD patched (ms) | Cache loop baseline (ms) | Cache loop patched (ms) |
| --- | ---: | ---: | ---: | ---: |
| 25 MHz | 19.18 | 10.83 | 72.95 | 40.18 |
| 50 MHz | 19.16 | 5.42 | 76.90 | 20.08 |
| PAL multiplier 8 | 19.38 | 9.54 | 71.65 | 35.43 |
| 28,375,160 Hz | 19.16 | 9.54 | 72.63 | 35.56 |

[All 22 profile runs](clock.csv) include 020 and 030 controls, 060 comparisons and seven AGA modes. The [C2PBench client](https://github.com/DrUiD-of-HaCra/SDL12-RTG/blob/1.2.15-r15/tests/c2p-modes.c) ran with the AGA driver and `--flip`. Its independent ADD loop repeats 32 dependent ADD.L instructions and one DBRA 8,192 times. The cache-only loop in [Cache-Timing](../../tools/amiga-68060-cache-timing.c) runs one million instructions. The flip times include conversion, memory traffic and presentation. Interrupts and guest scheduling can change individual samples.

The first fix left a second problem visible. With multiplier 8, the patched DIVU loop took 78.00 ms. At the equivalent explicit PAL frequency it took 148.99 ms. Commit `a8d91231` changes the clock used for explicit integer multiply and divide charges. The later `integer` build measured **27.17 and 27.16 clocks per DIVU.W** in the respective profiles using the separate [register probe](integer.csv).

## Revision and data index

The fork starts at `3268f986`. Follow the rows in order. A table may include older builds as controls. The columns `model` and `nominal` record expectations from the implementation.

| Commit | CSV label | Change and measurements |
| --- | --- | --- |
| `1da75e10` | patched | [68040 clock scaling](clock.csv) against stock |
| `a8d91231` | muldiv | [MUL and DIV multiplier accounting](integer.csv) |
| `ddf2968b` | integer | [Register multiply and divide costs by CPU](integer.csv) |
| `9ee46179` | shifts | [Register shift and rotate counts](shifts.csv) |
| `334901ff` | control | [Bit operations, MOVEM and integer branches](control.csv) |
| `1880d06c` | prediction | [68060 branch history and CACR controls](history.csv) |
| `ab6a9293` | dual | [68060 integer dispatch and forwarding](pairs.csv) |
| `79fe9919` | stalls | [68060 address register and index dependencies](addresses.csv) |
| `4caa94fb` | indexed | [68040 brief indexed MOVE](move.csv) |
| `3afe087e` | format | [Full extension words and selected 040 pipeline overlaps](formats.csv) |
| `bc54670d` | burst | [FAST32 data line fills and set conflicts](formats.csv) |
| `2d442cd2` | texprobe | [68060 memory transfers and FPU operands](texture.csv) |

## What the probes measure

The following values are guest clocks per operation or per complete sequence. Each row uses the same guest probe on both sides. EBC controls the 060 branch cache. ESS enables the 060 superscalar dispatch model. The `x8` and `pal8` clock labels refer to multiplier 8 and 28,375,160 Hz respectively.

| Probe | CPU and clock | Comparison | First | Second |
| --- | --- | --- | ---: | ---: |
| DIVU.L | 040 at 50 MHz | muldiv to integer | 1.00 | 43.89 |
| DIVU.L | 060 at 50 MHz | muldiv to integer | 1.00 | 37.83 |
| Mostly taken loop, per iteration | 060 at 50 MHz | control to prediction | 5.04 | 3.01 |
| Independent ADDQ.L pair | 060 at 50 MHz | dual, ESS off to on | 2.019 | 1.000 |
| Dependent ADDQ.L pair | 060 at 50 MHz | dual, ESS off to on | 2.000 | 2.004 |
| Brief indexed byte load | 040 at 50 MHz | dual to indexed | 1.00 | 3.00 |
| Full indexed load, null base displacement | 040 at 50 MHz | indexed to burst | 1.00 | 6.00 |
| Indexed byte copy | 060 at 100 MHz, ESS on | burst to texprobe | 1.00 | 2.00 |
| FMOVE.L Dn to FPn | 060 at 100 MHz, ESS on | burst to texprobe | 1.98 | 5.82 |
| FSDIV.X | 060 at 100 MHz, ESS on | burst to texprobe | 73.54 | 36.69 |
| Perspective gradient sequence | 060 at 100 MHz, ESS on | burst to texprobe | 19.90 | 17.91 |

A higher reported cost can be the intended result. For example, the indexed copy now charges the second memory operand. The branch and pairing models affect accounting while the interpreter executes instructions in program order.

## Application cross-check

ROLLER RC15 Full used the **same WinUAE build** (`2d442cd2`) for both runs below. Only the application's software compositor changed. This experiment shows how the model helped identify expensive code. It gives no measure of a host emulator speedup.

| CGX fullscreen LUT8 | Original frame (ms) | Revised frame (ms) | Original presentation (ms) | Revised presentation (ms) |
| --- | ---: | ---: | ---: | ---: |
| 640 x 400 | 157.690 | 133.624 | 32.360 | 8.360 |
| 800 x 600 | 440.036 | 201.536 | 252.019 | 13.486 |

[Frame samples](frames.csv) cover the Grid16 start with music, Z32 and a 100 MHz 060. DepthNative is the original compositor and Align is the revision. Means use frames 6 through 50, one pass per size and build. Run `Track5Cars racebench grid16 music csv full 640 software mip=7 mipbg=32 mipwalls=64 miproad=128 mipcars=64 lod=sprite far=12 terrain=front` with the 640-wide artwork and repeat with 800. The captures use local RC15 builds. The application binaries and assets are excluded.

At 800 x 600 the original loop performed 480,000 horizontal divisions per frame. The revised loop expands four HUD indices to five and copies the native background for transparent blocks. The guest SDL_UpdateRect call took 3.33 and 3.46 ms respectively in separate instrumented runs.

A separate replay compared 100 frames before and after compositing at maximum speed with CE and JIT disabled. The displayed FPS value was fixed and the temporary CSV filename notice suppressed. Both sets of 100 checksums matched across builds. These checks cover the pixels supplied to SDL before unlock. They do not cover display readback.

## Reproducing the measurements

1. Build the baseline and the target commit with matching generated CPU sources. The recorded builds used x64 Release, MSVC v145 and Windows SDK 10.0.26100.0. Follow the [WinUAE build instructions](../../README.md).
2. Use a private PAL Workbench 3.1 machine. Select real CPU speed, CPU and memory CE, blitter CE, compatible mode, both caches where supported, matching FPU for 040 or 060, MMU off and JIT off. Set either the explicit frequency or the multiplier. Confirm the effective settings at runtime. The initial AGA comparisons used 2 MiB Chip RAM and 128 MiB Z3 Fast RAM. The application test used CGX with 32 MiB RTG memory.
3. Build the Amiga probes in [tools](../../tools/) using the command in each file header. Use the same guest binary for both sides of each comparison. Build the integer probe at `ddf2968b` for integer.csv and at `9ee46179` for shifts.csv. Run from Fast RAM with a 1 MiB stack. Use isolated sessions for probes that write CACR or PCR. For history.csv compile the control probe with `-DTEST_BRANCH_HISTORY` and start with EBC enabled. For move.csv build the stall probe with `-DTEST_MOVE040`.
4. Record the guest PAL EClock frequency and samples. Convert ticks to CPU clocks using the selected CPU frequency. Retain the same controls and loop counts across compared builds.

For example, build the last guest probe from the repository root and run `TexTiming` without arguments on the isolated 060 guest.

```text
m68k-amigaos-gcc -m68060 -O2 -mcrt=nix20 -o TexTiming tools/amiga-tex-timing.c
```

For texture.csv subtract the median empty DBRA loop from the median probe ticks over five samples. Multiply the difference by CPU Hz and divide by 709,379 and 100,000 repetitions. At 100 MHz with ESS enabled, the revised byte copy took 1,516 ticks against 97 empty ticks, or 2.00 clocks per copy. The format, address dependency and dispatch probes use 25,000, 50,000 and 200,000 repetitions respectively. The integer test uses three samples and a one-clock ADDQ control over 200,000 operations. History rows include their loop overhead.

### Host checks

From the repository root in an x64 Visual Studio developer PowerShell, leave assertions enabled and run the five standalone checks. The decoder tests use the same include paths as gencpu.

```powershell
$flags = @('/nologo', '/EHsc', '/O2', '/DWIN32', '/D_CONSOLE', '/Iinclude', '/I.', '/Iod-win32')
cl @flags /c readcpu.cpp cpudefs.cpp
if ( $LASTEXITCODE )
{
    throw 'Decoder build failed'
}
foreach ( $test in 'branch060', 'burst040', 'issue060', 'changeuse060', 'move040' )
{
    $objects = @()
    if ( $test -notin 'branch060', 'burst040' )
    {
        $objects = @('readcpu.obj', 'cpudefs.obj')
    }
    cl @flags "tools/$test-test.cpp" @objects
    if ( $LASTEXITCODE )
    {
        throw "Build failed for $test"
    }
    & "./$test-test.exe"
    if ( $LASTEXITCODE )
    {
        throw "Check failed for $test"
    }
}
```

All five checks passed at `2d442cd2`. The decoder checks counted 16,296 eligible issue encodings, 37,959 change/use encodings and 192 brief indexed loads plus 192 stores.

## Limits and open questions

- **040 instruction overlap.** The isolated LEA then ABCD loop gives 7 clocks, while [the manual's longer example](https://www.nxp.com/docs/en/reference-manual/MC68040UM.pdf#page=297) gives 8. The reverse order gives 5 in both cases. Reproducing the surrounding sequence and comparing a hardware trace would help explain the difference.
- **060 dependencies.** The model uses selected waits and bypasses from [chapter 10](https://www.nxp.com/docs/en/data-sheet/MC68060UM.pdf#page=306). A probe that matches the model verifies its implementation. It cannot determine how often a physical processor incurs the maximum wait.
- **Memory.** The FAST32 estimate assumes a zero-wait burst and a 1:1 bus to core clock ratio. Real accelerator boards have different bus ratios, memory controllers and wait states. Cache conflicts and instruction overlap can interact.
- **Scope.** The FPU probes cover selected operations and [operand transfer costs](https://www.nxp.com/docs/en/data-sheet/MC68060UM.pdf#page=321). The tables do not establish timing accuracy for other FPU instructions, MMU or JIT execution. No physical board measurements were used to fit these results.
