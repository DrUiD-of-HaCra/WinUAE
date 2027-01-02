# WinUAE x64 JIT audit

Observed in `timing/040-060-integer` at `8db01ade4923ea87ab63cc1c5cb7fa77860c3c1f`, WinUAE 6.1.1 public beta 0. The input tree had no tracked changes. The local HyperJIT plan was untracked. This audit covers the fast x64 68060 path. The earlier non-MMU cycle-exact interpreter experiments run with the JIT disabled.

## Execution map

```text
newcpu.cpp / m68k_run_jit
  pushall_call_handler -> cache_tags
    miss -> execute_normal -> cpufunctbl -> cpu_history[] -> compile_block
    warmup stub -> exec_nostats or recompile_block
    verified handler -> direct_handler
      generated x64 -> linked successor / cache_tags / popall_do_nothing
      unsupported opcode -> cpufunctbl or nfcpufunctbl -> continue or exit
  check_uae_int_request -> do_specialties when requested
```

All support functions below are in [compemu_support_x86.cpp](../../jit/x86/compemu_support_x86.cpp) unless noted. [compemu_support.cpp](../../jit/compemu_support.cpp) selects the backend. The ARM code is independent.

- [newcpu.cpp](../../newcpu.cpp) selects `m68k_run_jit` for the applicable 020+ cache-enabled configuration. `execute_normal` runs the interpreter while recording host opcode pointers and special memory flags. It ends the trace at `end_block`, MAXRUN (1024), special flags or an interrupt. This history can differ from a linear byte range. The trace charges four CYCLE_UNITs per instruction here. The emitted exits subtract `scaled_cycles(totcycles)` from countdown and return to the emulator when due.
- [gencomp.cpp](../../jit/x86/gencomp.cpp) generates opcode handlers via `gen_opcode`. `build_comp` builds compiler tables from the full-flags and no-flags variants. `compile_block` looks up a block by PC, handles cache pressure and the compilation countdown. The UAE optcount table starts at four, skips zero levels and reaches a negative terminal count. A level-zero or unsafe special-memory stub jumps to `popall_exec_nostats`. These counts decide compilation, not lifetime execution frequency.
- Backward dataflow starts with FLAG_ALL at the exit. It combines use/set masks and handles the sticky Z dependency. With compnf enabled, dead results permit `nfcompfunctbl`. `make_flags_live_internal`, `flags_to_stack`, `clobber_flags` and `flush_flags` manage host condition codes. The one-instruction cross-block lookahead is explicitly disabled in this checkout.
- [compemu_midfunc_x86.cpp](../../jit/x86/compemu_midfunc_x86.cpp) uses the virtual register machinery (`alloc_reg_hinted`, `readreg_specific`, `flush_reg`, `f_alloc_reg`). [codegen_x86.cpp](../../jit/x86/codegen_x86.cpp) emits machine instructions into the translation cache allocated by `alloc_cache`. [compemu_fpp_x86.cpp](../../jit/x86/compemu_fpp_x86.cpp) handles FPU translation. `jit_sets_fpu_state` also protects task-switch state. Failure synchronizes state, PC and instruction PC before calling the opcode handler.
- `register_branch` records two possible destinations. Known conditional or constant exits use `get_handler`, `emit_jmp_target` and `create_jmpdep`. `set_dhtu` repatches dependencies. Computed targets select a cache tag. The non-direct handler compares the full host PC and routes collisions to `popall_cache_miss`. `flush_icache_lazy` and `block_check_checksum` support revalidation. `flush_icache_hard` clears the cache. Neither a PC nor a host buffer pointer identifies a translation across reuse.
- [memory.cpp](../../memory.cpp) maps banks and shared views (`map_banks`, `add_shmmaps`). `get_virtual_compile_pc` uses the native mapping offset where applicable and the recorded PC pair otherwise. Ordinary directly mapped guest RAM stores big-endian bytes. The emitter has 16/32-bit swap operations. The x64 host instruction stream has its own byte order. The read/write paths test special memory flags, distrust settings and `jit_use_memory_helpers()` (`jit_n_addr_unsafe && !canbang`). They can call bank handlers via `readmem` and `writemem`. High natmem alone does not establish that every access uses a handler. Mirrored banks and device callbacks preclude assuming one interchangeable linear RAM image.
- `prepare_compiled_exception_state` and `sync_compiled_exception_state` track potential faults. See also [exception_handler.cpp](../../jit/x86/exception_handler.cpp) and the guarded bus-error recovery in `m68k_run_jit`. The measurements exclude MMU, CPU threading and cycle-exact execution. They do not test MMIO, interrupt precision, SMC or FPU exception equivalence.

## Matching states

`USE_MATCH` is **0**. Initialization sets the default virtual requirements to L_NEEDED and native bindings to L_UNKNOWN. The guard excludes `big_to_small_state` and the caller-recompilation analysis. However `match_states` is called on linked edges and verified entries. It can check checksums, discard unneeded virtuals, calls `flush(1)`, then satisfies any native demands. `flush` synchronizes flags and PC, handles dirty integer and FPU values and skips clean state. A call to this function during compilation gives no dynamic spill count. The switch is unchanged. Any experiment must check both paths, changed successor contracts, invalidation and recoverable state on side exits.

## Host and open questions

The local i7-12700H reported 14 cores and 20 logical processors. [host.cpp](../../tools/hyperjit/host.cpp) reported type 0x40 on logical CPUs 0–11 and 0x20 on 12–19. Logical CPU 2 was selected. XCR0 was 0x7, AVX, AVX2 and MOVBE were available, AVX-512F was unavailable. These are features visible to this process. No PMU counters, instruction latency measurements or thermal telemetry were collected.

The [baseline and experiment proposals](01_baseline.md) distinguish measured entry counts from hypotheses about costs. In particular, a frequent direct edge may still materialize registers, an apparent load may be a required exception checkpoint, and a swap may feed live flags.
