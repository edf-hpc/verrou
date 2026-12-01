# Reference corpus

Freezes the behaviour of verrou-Valgrind before the rewrite, so that the new
version can be compared to it bit for bit in every reproducible mode.

## Usage

```bash
make check VALGRIND=valgrind           # compares to ref/<arch>/ (nothing is compiled)
make gen   VALGRIND=valgrind           # regenerates ref/<arch>/ (reference verrou)
make bins                              # rebuilds bin/<arch>/corpus (musl-gcc)
make bench VALGRIND=valgrind           # performance bench (about 3 min)
./corpus.py list                       # list of cases
./corpus.py check --only 'ops\.upward' --keep /tmp/res   # one case, results kept
```

As the other tests, the Makefile uses the installed verrou (`env.sh` of the
installation path). In the source tree, without installation:
`make check VALGRIND=$PWD/../../../vg-in-place`
(the `verrou_dd_*` tools are then taken from `../../pyTools`).

## Binary

The programs are linked in one multi-call binary, `bin/<arch>/corpus PROGRAM
[ARGS...]`, committed with the references, so that `check` runs on any
machine (CI included) without depending on the compiler, the libc or the libm
of the system:

- statically linked with musl (`musl-gcc`, package `musl-tools`): the libc
  and the libm are in the binary, and their code is the same whatever the CPU
  (no ifunc, unlike the static glibc);
- one binary for all the programs (`main` of each program renamed
  `main_PROGRAM`, dispatch in `src/corpus_main.c`): the libc is stored once
  (about 120 kB, 60 kB compressed in git);
- reproducible build (no build-id, debug paths relative to the top of the
  valgrind tree, `verrou.h` and `valgrind.h` of the source tree): `make bins`
  gives the same binary from the same sources and compiler.
  `bin/<arch>/BUILD_INFO` records the compiler and the libc.

After a change of `src/`: `make bins`, `make gen` with the reference
verrou-Valgrind, and commit `bin/<arch>/` and `ref/<arch>/` together. `check`
refuses a binary different from the one of `ref/<arch>/META`, and skips an
architecture without binary. Binaries: `x86_64` (packed operations with SSE,
AVX2 and FMA) and `aarch64` (NEON); the aarch64 binary and references are
generated on an aarch64 machine (or a qemu-system-aarch64 virtual machine).

The libm being in the binary, it is instrumented like the code of the
program: the automatic exclusion of the libm (`--libm=auto_exclude` detects
`libm.so`) and the instrumented libm (`--libm=instrumented`, loaded by
`LD_PRELOAD`) are not covered by the corpus.

`VALGRIND` can be any command accepting `--tool=verrou` followed by verrou
options: this is how the new version (`verrou` launcher) will be compared
to the corpus.

## Content

| Program | What it exercises |
|---|---|
| `src/ops.c` | All the instrumented operations: add, sub, mul, div, sqrt, FMA, conversions; float and double scalars, packed: SSE (2 doubles, 4 floats) and AVX (4 doubles, 8 floats) on x86_64, NEON (2 doubles, 4 floats) on aarch64. Special values (±0, denormals, `DBL_MAX`, exact cases; infinities and NaN produced by overflows and invalid operations) and fixed pseudo-random values, including cancellations. 18,816 results on x86_64 |
| `src/algos.c` | Common algorithms: naive and compensated sums, vectorized dot product, axpy, Horner, Muller recurrence, Newton, Gauss on a Hilbert matrix, 2D stencil, libm calls. 1 or 4 threads |
| `src/clreq.c` | Client requests of `verrou.h`: hard and soft start/stop, rounding mode set by the program, seed, deterministic sections, prandom, instrumentation queries, counters and messages in the log |
| `src/naninf.c` | NaN and Inf produced by scalar, packed (SSE and AVX, or NEON) and FMA operations, one function per case |
| `src/denorm.c` | Denormals produced or read by scalar and packed operations; denormal counters printed and reset by client requests |

Each result is printed exactly (`%a`).

| Cases (107) | Modes, options | Reference outputs |
|---|---|---|
| `ops.MODE`, `algos1.MODE`, `algos4.MODE` | 21 reproducible modes (all programs) + 4 seeded modes (single thread) | numerical output, counters |
| `ops.vprec_*`, `algos1.vprec_*`, `algos4.vprec_bf16` | `--backend=vprec`: default, bfloat16, binary16, tf32, precision 30 in `full` and `ib` modes, `ieee`, precision 40 with daz/ftz | numerical output, counters |
| `clreq.{random_det,nearest,upward,upward.instr_atstart_no}` | client requests | output (values returned by the requests), log |
| `naninf.{nearest,upward,random_det,nocheck}` | `--check-nan`, `--check-inf` (and `=no`) | output, log (errors with their location) |
| `denorm.check_count_gen`, `denorm.count`, `denorm.{ftz,daz,dazftz}` | `--backend=checkdenorm`, `--check-denorm`, `--count-denorm`, `--cdi-gen-file`, `--cdo-gen-file`, daz/ftz modes | output, log, generated source lines |
| `algos1.artefacts` | nearest | `--gen-exclude`, `--gen-source`, coverage (`--trace`, reduced to symbol/file/line) |
| `algos1.upward.exclude_kernels` | `--exclude` of the kernel | native kernel results |
| `algos1.upward.source_subset` | `--source` (2 lines) | only these lines perturbed |
| `ops.iomatch_startstop.{upward,random_det}` | IOMatch: `stop` then `start` when some lines are printed, `display_counter`, `reset_counter` | IOMatch log, output, counters |
| `algos1.verrou_dd_line` | `verrou_dd_line`, `random_det`, seed 1 | ddmin found |

**Modes.** Reproducible whatever the scheduling (checked with 4 threads):
`nearest upward downward toward_zero away_zero farthest float native ftz daz
dazftz`, the hash-based variants `random_det random_comdet random_scomdet
nearness_det nearness_comdet nearness_scomdet prandom_det prandom_comdet`, and
`sr_monotonic sr_smonotonic`. With a seed, in a single thread only (the draws
follow the order of the operations): `random nearness prandom random_instr`;
this part is specific to verrou-Valgrind, as another engine may draw in
another order. Seed: `--vr-seed=42`.

## Reference format (`ref/<arch>/`)

- `stdout`: complete output when it has at most 200 lines; otherwise a digest
  by group (first word of the line: number of lines and SHA-256), which
  points to the faulty operation (`dadd`, `avx_fmadd`...). The complete outputs
  can be regenerated with the reference verrou-Valgrind. The sign of the NaN
  (`-nan`) is kept only with the verrou backend in `nearest` or `native` mode
  (operations kept in the IR, native NaN). Otherwise the NaN computed from two
  NaN operands by the compiled backend depends on the compiler which built
  verrou (operand order), and `-nan` is replaced by `nan`.
- `counters`: operation counters table of the log, without pid or path.
- `log` (client requests, NaN/Inf, denormals): verrou log after the header,
  i.e. errors with their backtrace (without address), messages, counters
  tables and error summary; without pid, paths reduced to the file name. The
  seed of a deterministic section depends on the pid: it is masked, and
  `clreq` records instead that the section gives the same result twice.
- `cdi_gen`, `cdo_gen`: source lines reading / producing denormals.
- `gen_exclude`, `gen_source`, `source_list`: paths reduced to the file name, sorted lines.
- `cover`: `symbol  file  line  executions`.
- `iomatch_log`, `dd_result`: IOMatch log, ddmin (source lines).
- `verrou.h` uses `vr_RoundingMode` and `Bool` without defining them;
  `src/clreq.c` documents the calling conventions it relies on.
- `META`: valgrind version, seed, compiler and libc of the binary,
  **SHA-256 of the binary**. The references are valid for this binary only:
  `check` refuses another one. Source line numbers appear in the
  references: changing `src/` requires regenerating them.
- `ref/bench_baseline.csv` (not by architecture): one bench measurement
  (Haswell i5-4460), not compared automatically; redo it with
  `./bench.sh ref/bench_baseline.csv`.

## Not covered yet

Instrumented libm (`--libm=instrumented`) and automatic exclusion of the
libm (static binary), `back_cover` traces, other tools
(`verrou_dd_sym`, `_task`, `_stdout`, `_back`, `post_verrou_dd`,
`verrou_plot_stat`), `verrou_control`, `--check-cancellation`,
`--check-max-float`, `mcaquad` backend, client requests `VERROU_DUMP_COVER`,
`VERROU_GENERATE_EXCLUDE_SOURCE`, `VERROU_REGISTER_CACHE`, x87, AVX-512 (no
AVX-512 machine), MPI.
