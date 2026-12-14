## [UNRELEASED]

This version is based on Valgrind-3.28.0.

### Added
	- Added the verrou command, equivalent to valgrind --tool=verrou (verrou options and valgrind core options): scripts using it stay independent of the instrumentation engine. The documentation and the examples use it.
	- NaN/Inf detection (--check-nan/--check-inf) is now available with all backends (vprec, mcaquad, checkdenorm).
	- Added the rounding mode random_instr: the direction (upward or downward) of an instruction is drawn during the instrumentation and does not depend on the instrumentation status of the other instructions (with --libm=instrumented: one direction for each function and type).
	- The exclusion files (--exclude) accept the wildcards * (any sequence of characters) and ? (any character) in the function and object names, anywhere in the name. The rules without wildcard are looked up in a hash table (faster with the long lists of the delta-debugging).
	- Added --trace-exclude (VERROU_TRACE_EXCLUDE) to remove symbols from the ones selected by --trace, and the option --trace-file-exclude= of post_verrou_dd.
	- The names of the files read by verrou (--exclude, --source, --warn-unknown-source, --trace, --trace-exclude and the equivalent environment variables) are now expanded as the other file names: %p (pid), %n, %q{VAR} (environment variable), %% (a literal % must now be written %%). The expansion is implemented in verrou (vr_expand.c, the same for all the instrumentation engines); its errors (unset variable, invalid % sequence) are reported with the option and exit with code 1.
	- Added the client request VERROU_GET_API_VERSION (version of the client request API, VERROU_API_VERSION in verrou.h).
	- Added the inventory of the interfaces (docs/interfaces: options, environment variables, client requests, monitor commands, IOMatch keys, python tools, generated from the sources) and the specification of the file formats.
	- Added verrou_dd_metamodel to build from the cache of any verrou_dd_* an anonymized metamodel of the code (failure probability of the ddmin, interactions, graded and alternative clauses, residual failures, computation time), with optional new samples (--ratio=) and merge of several caches of the same search space.
	- Vector operators of the verrou backend: a packed instruction (double x2, x4, float x4, x8: add, sub, mul, div, sqrt) is one call of the backend instead of one call per lane, also with --float=yes for the 64Fx4 operations. With the SIMD types of std::experimental::simd (C++17, configure --enable-verrou-simd=auto|yes|no, default auto), the rounding is computed in vector registers for upward, downward, toward_zero, away_zero, random, prandom (and variants) and, in float, the deterministic and nearness modes. Same results, bit for bit, as the scalar operators. Packed operations 10 to 25% faster in AVX (up to 64% with prandom), stencil 4 to 12% faster.
	- configure --enable-verrou-vector-rng (default no): random, nearness and prandom draw their random numbers in vector registers in the vector operators (4 streams of xoshiro256++), 13 to 61% faster on the packed operations. Reproducible with the seed, the thread and fork seeds, but the results obtained with a given seed differ from the ones without this option. The configuration of the vector operators is printed with -v (Backend verrou vector operators) and exported by env.sh (VERROU_COMPILED_WITH_VECTOR_RNG).

### Changed
	- The C++ sources of verrou are compiled with the C++17 standard (formerly C++11, or C++17 with the SIMD vector operators): a C++17 compiler is required (gcc >= 7, clang >= 5), checked by configure.
	- Exact results and results rounded to zero of the verrou backend: x/inf and sqrt(0) are exact again (nearness and variants gave -denorm_min, random and prandom of double gave NaN, since at least v2.7.0) ; the mul and div of double rounded to zero no longer give NaN with random and prandom (and variants) ; away_zero moves a result rounded to zero to the smallest denormal (instead of keeping the zero). With a pseudo-random rounding mode (random, prandom, nearness...), the exact operations no longer draw a random number: with a given seed, the results can differ from the previous version.
	- random_scomdet and nearness_scomdet: the cast of a negative double to float hashed its input rounded to float (the positive values: the double), so that cast(-x) was not -cast(x) (50% of the values with random_scomdet, 33% with nearness_scomdet). The results of these modes change for the casts of negative values. The scalar operators of these modes are 2 to 6% faster (vecBench).
	- The configure option --with-verrou-denorm-hack is removed: the directed and random rounding modes always perturb the float and double operations rounded near the underflow. The error of the float mul, div and sqrt is computed in float above 2^-100 (exact there) and in double below, where it would underflow in float (former default, --with-verrou-denorm-hack=float); the former none value left 43% of mul, 5% of div and 16% of sqrt rounded near the underflow unperturbed, and the double operations no longer need a hack. The float error above 2^-100 removes the cost of the former hack (vecBench: div and sqrt at the level of none, mul unchanged or faster).
	- Seed in the child of a fork without exec (--vr-seed-fork=reset|keep, VERROU_SEED_FORK, default reset): the child gets a new seed, mix of the seed of the parent and of the number of the fork (reproducible), instead of drawing the same random numbers as its parent (workers of python multiprocessing); the files written at the end (--gen-exclude, --gen-source, --c[cdi|cdo]-gen-file) get the pid of the child (%p). The seed of the child is printed with -v. --vr-seed-fork=keep gives the former behavior.
	- Output files of the child of a fork without exec (traces, backtraces, IOMatch logs, --gen-* files): the child writes its own files, with its pid (%p), instead of mixing its output with the file of its parent (with duplicated lines of the buffer not flushed at the fork). The counters restart from 0 in the child, so that the counts of the parent and of the child add up: coverage (first dump cover-0), operations (--count-op), denormals (--count-denorm), counts of the IOMatch patterns; the files of the addresses of the blocks start with the content of the file of the parent; the data collected for the files written at the end and the state of IOMatch are kept. A child which calls exec creates no file; a file name without %p is not written by the child (warning). The output files are also written when verrou exits before the end (IOMatch apply: exit, error of the user), instead of losing the end of their buffer. Limitation: the process of the IOMatch command filter_line_exec is shared by the parent and the child.
	- Seed by thread (--vr-seed-thread=per-thread|shared, VERROU_SEED_THREAD, default per-thread): each thread has its own random generators (verrou and mcaquad backends), seeded from the seed of the process and its rank of creation; with the same seed the results no longer depend on the scheduling of the threads. The main thread keeps the seed of the process: single-threaded programs give the same results as before. The deterministic modes are unchanged. VERROU_SET_SEED seeds again all the threads. --vr-seed-thread=shared gives the former behavior.
	- verrou_control: the control protocol (commands and replies, specified in pyTools/verrouControlProtocol.py) is separated from its transport (pyTools/verrouControlTransport.py: vgdb with the Valgrind engine); several commands can be given in one call (executed in the order of the command line, --kill always last, in one request: the process is stopped once). A process which cannot be reached is reported and the other ones are handled (return code 1).
	- NaN/Inf detection is selected during the instrumentation: no cost anymore with --check-nan=no --check-inf=no.
	- NaN/Inf detection is done after the backend call with all the backends: with --unfused=yes only the final result of a FMA is checked.
	- The nearest operators are inlined in the instrumentation wrappers (about 10% faster).
	- The operations of the vprec backend no longer call the logger (4 calls by operation, a trace shown only with VFC_BACKENDS_LOGGER_LEVEL=debug, now compiled only with -DVPREC_DEBUG_OPERATIONS): about 25% faster. A unit test checks that no backend calls a service of interflop_stdlib, the libc or Valgrind during an arithmetic operation.
	- The nearest and native rounding modes of the verrou backend keep the operations in the IR, with the NaN/Inf detection also done in the IR (about 2x faster on x86_64, with --unfused=yes the FMA still use the wrappers). The NaN payloads are now the same as the native execution when both operands are NaN.
	- The operators are selected with generated tables: reduced memory usage and compilation time of vr_main.c.
	- The suppressions of verrou errors now work, including the ones generated by --gen-suppressions.
	- The backtrace options no longer panic with --backend=mcaquad on a block containing only sqrt operations.
	- --IOmatch-file-pattern: a failed open is ignored, and an action on the close of the file no longer aborts valgrind.
	- IOMatch (--IOmatch-clr) also matches the output written with the writev syscall (stdio of musl), and only the bytes actually written are matched (no line on a failed write).
	- The monitor command rounding without argument no longer crashes valgrind.
	- The options of the verrou tool are defined in one table (vr_clo_table.py), from which the parsing of the options and of the VERROU_* environment variables, the bash completion and the inventory of the interfaces are generated. The bash completion now proposes all the values (daz, dazftz) and all the boolean options, and no longer an option which does not exist (--vprec-error-mode).
	- The errors of the user or of the environment (invalid or incompatible options, invalid IOMatch script, unreadable or invalid rule files, output directories which cannot be created, invalid client request) print "Error: <message>" and exit with code 1, instead of the report of an internal error ("the 'impossible' happened"). The internal errors report to the issues of verrou instead of www.valgrind.org.
	- A panic of verrou during the initialisation (options, post_clo_init) no longer ends in a segmentation fault (patch of Valgrind: valgrind.panic_init.diff).
	- IOMatch: a script without bmatch nor cmatch key no longer panics ; an invalid permutable-bmatch-indexes is reported at the initialisation ; close(-1) of the application is no longer the close of the matched file.
	- The monitor command instrumentation on|off works without the optional argument hard|soft (hard by default).
	- --gen-source no longer lists the lines without floating-point operation which follow a floating-point line in the same IRSB (reduced search space for verrou_dd_line).
	- The sign of the rounding error of the double multiplication and division is now correct near the underflow and for small divisors: the directed and random rounding modes no longer keep the nearest result in these cases (the hack on the multiplication of --with-verrou-denorm-hack=double is replaced).
	- Without FMA (--enable-verrou-fma=no), the sign of the rounding error of the multiplication and division is now also correct for large values (Dekker split overflow) and for the float division.
	- The cast of double to float, the FMA (float and double) and the functions of Interlibmath rounded to zero or near the underflow are now perturbed by the directed and random rounding modes (upward, downward, toward_zero, away_zero, random*, prandom*, random_instr): their error underflowed in the output type and the operation was considered exact (45% of the casts and FMA in these ranges kept the nearest result, unitTest/specialValues/test_directed). The error of the float FMA (nearness, sr_monotonic) is computed in double.
	- Without FMA (--enable-verrou-fma=no), the multiplications rounded near the underflow no longer move to the wrong neighbour with nearness (and variants), sr_monotonic and sr_smonotonic: the error of the float multiplication is computed in double (same values as with the FMA), the one of the double multiplication with arguments scaled up below 1e-270.
	- With --unfused=yes, the FMA are no longer perturbed when the instrumentation is stopped with the soft instrumentation (without --float=yes).
	- New format of the cmd.last file of the delta-debugging caches: a Cwd: line replaces the PWD variable and the arguments of the Cmd: line are quoted for the shell.
	- The trace files (--trace, --trace-exclude) have the format and the matching of the exclusion files: wildcards * and ? anywhere in the names (a name beginning with * no longer matches every name), comments (#) and empty lines ignored (a comment on the last line, without end of line, was read as a rule).
	- In an exclusion file, a name beginning with * (*foo) no longer matches every name, but only the names ending with foo.
	- The output directories (--output-trace-rep, --gen-backtrace) are created even when their name contains a space, and a failed creation is reported with the option.
	- The environment variables VERROU_VPREC_DAZ and VERROU_VPREC_FTZ are no longer ignored: the VERROU_* variables are processed as the command line. No option of verrou can be changed at run time by the v.clo monitor command anymore (the configuration is used at the initialization).
	- verrou.h can be included without any definition (vr_RoundingMode, Bool) from the program.
	- VERROU_SET_ROUNDING_MODE and the monitor command rounding accept the name of the rounding mode in lower case (as --rounding-mode=, including dazftz, but not the deprecated average* names) or upper case. The backend follows the rounding mode at runtime: ftz, daz and dazftz select the checkdenorm backend, the other modes the verrou backend (switching to ftz, daz or dazftz aborted valgrind, and the change of rounding mode under the checkdenorm backend had no effect). With the detection of denormals (--check-denorm, --count-denorm, --cd[io]-gen-file), only nearest, native, ftz, daz and dazftz are accepted; ftz, daz and dazftz are refused with --check-max-float and --libm=instrumented. With the mcaquad and vprec backends, the change of rounding mode is refused with a message (it was accepted without effect).
	- An unknown verrou client request (request of a newer verrou.h) returns 0, as the requests without value: VERROU_GET_API_VERSION returns 0 under a verrou older than the request in the next versions.
	- The environment variables of libverrouTask are prefixed by VERROU_ (VERROU_TASK_LIST, VERROU_GENERATE_TASK_LIST...); the former names are deprecated.
	- post_verrou_dd no longer loops forever when the delta-debugging was run without any VERROU_* variable in the environment.
	- Without xoshiro (--enable-verrou-xoshiro=no), the booleans of the random rounding of Interlibmath (--libm=instrumented) are no longer the same as the ones of the instrumented operations (the first word of the generator was drawn before the mask of the libm seed).

---



## v2.7.0 - 2026-03-24

This version is based on Valgrind-3.26.0.

### Added
	- Added verrou_dd_back to perform delta-debugging with the backtrace search space.
	- Enabled chaining of all verrou_dd_* with post_verrou_dd.
	- Improved delta-debugging parallelism.
	- Improved delta-debugging progress reporting.
	- Added delta-debugging cache cleanup triggered on keyboard interruption (e.g., Ctrl‑C).
	- Added a practical summary to delta-debugging tools.
	- Integrated VPREC (many thanks to Yohan Chatelain and the Verificarlo team).
	- Improved performance of verrou_dd_stdout thanks to the new IOMatch key permutable-bmatch-indexes.
	- Added a FAQ section to the documentation.
	- Added counters for operations involving subnormal numbers.
	- Added a --enable-verrou-optim=no configure flag to reduce memory usage during compilation.
	- Added daz/dazftz rounding modes.
	- Added an unfused FMA option.

### Changed
	- Updated GPL and LGPL to version 3 to match the Valgrind license.
	- Marked average and average_[[[s]com]det] rounding modes as deprecated.
	- Renamed average and average_[[[s]com]det] rounding modes to nearness and nearness_[[[s]com]det].
	- Various bug fixes.

---

## v2.6.0 - 2024-10-15

This version is based on Valgrind-3.23.0.

### Added
	- aarch64 support
	- option --float=yes
	- soft and hard stop/start client request
	- performance optimization (direct call to backend with rounding postfix)
	- performance optimization (new llo instrumentation)
	- verrou_dd_stdout
	- verrou_dd_clean
	- bash_completion scripts
	- various options for verrou_plot_stat
	- extendStdoutPrecision: library loadable by LD_PRELOAD to force std::cout<< std:precision(17) at initialization
	- Option --seed for verrou_dd_*, verrou_plot_stat and post_verrou_dd tools
	- Interlibm extension (all rounding modes and almost all libm functions)
	- Interlibm integration (--libm=instrumented)
	- Distinction between sr_smonotonic and sr_monotonic

### Changed
	- sr_monotonic rounding mode is now named sr_smonotonic
	- vr_expect format is renamed iomatch
	- verrouSynchro.so is renamed libverrouTask.so (synchro is renamed task in the API)

---

## v2.5.0 - 2023-05-26

This version is based on Valgrind-3.21.0.

### Added
	- Add sr_monotonic rounding mode
	- Add [random|average]_scomdet rounding mode
	- Add prandom rounding mode with various update strategies
	- Add away_zero rounding mode
	- Add instrumentation of hardware sqrt
	- Add --with-verrou-denorm-hack option in configure
	- Add Nan and Inf detection in Interlibm
	- Add xxhash (by default) for [random,average]_[det|comdet|scomdet] and sr_monotonic

### Changed
	- Code factorization in python tools
	- Performance optimization
	- verrou_dd_* is now resilient to invalid heuristics
---

## v2.4.0 - 2022-12-15

This version is based on Valgrind-3.20.0.

### Added
	- Add new rounding mode [random,average]_[det|comdet]
	- Add --enable-verrou-check-naninf in configure
	- Add post_verrou_dd for verrou_dd_line post-treatment
	- Add option --warn-unknown-source (used by default in verrou_dd_line)
	- Add --vr-instr-[flt|dbl|llo|vec[2,4,8]] options
        - Add option --check-max-float
	- Add a valgrind error for +/-inf detection
	- Add a Dockerfile
	- Add option --rddmin-heuristics-line-conv to verrou_dd_*
	- [EXPERIMENTAL] Add new rounding mode prandom

### Changed
	- Use by default xo(ro)shiro prng
	- Test switch between rounding mode is done during instrumentation (instead of each fp operation)
	- Demangle C++ name in verrou_dd_[sym,line] stdout
	- Bug fix: Do not generate VR_ERROR_UNCOUNTED error if the op is not perturbated
	- Filter the low number of samples for srddmin : never below the number of threads and never below a param which depends of an estimated failure probability.
	- plotStat become verrou_plot_stat and can use multiple threads
	- Cast and FMA are now considered as unknown vectorized type.
	- Migration from travis to github action
	- The option --vr-instr (and VERROU_INSTR env variable) accepts multiple args (separated by ,)
	- Add flags in BB coverage for BB with modified fp operation (F) and one for cmpFloat (?)
	- Bug fix : --gen-exclude take into account --exclude
	- The configure flag --enable-verrou-fma set by default
---

## v2.3.1 - 2021-05-31

This version is based on Valgrind-3.17.0.

### Added
 - [EXPERIMENTAL] verrou_dd_syncho
	- Enable temporal delta-debug
	- Enable delta-debug for python code
 - checkdenorm back-end
        - The option --rounding-mode=ftz enable mode flush to zero
 - delta-debug improvments
	- Options with cmd options and env variables.
	- Add symlink FullPerturbation and NoPerturbation
	- Use relative path to print delta-debug progress
	- Add --cache option
	- Add heuristics to improve delta-debug (--rddmin-heuristics-cache= and --rddmin-heuristics-rep= options)
	- Add option --res-with-all-samples to be able to compare estimator between ddmin-*
	- Add parallelism (for samples and dichotomy)

### Changed
	- The option --demangle=no is no more required for --gen-exclude, --exclude, --gen-source, --source  options  and so for the delta-debug process
	- License change : The verrou backends and python tools switch to LGPL v2.1. The frontend remains in GPL.

---

## v2.2.0 - 2020-01-08

This version is based on Valgrind-3.15.0.

### Added

- [EXPERIMENTAL] MCA back-ends
  - use with valgrind option `--backend=mcaquad`
  - deactivate support for MCA back-ends with configure switch `--enable-verrou-quad=no`

- [EXPERIMENTAL] code coverage generation (`--trace=FILENAME`)

- Generate the list of cancellations (`--cc-gen-source`)

### Changed

- Two scripts `verrou_dd_line` and `verrou_dd_sym` replace
  `verrou_dd`.

- Bug fix related to the random generator.

- Bug fix: use the PID to generate the search space name.  This allows
  using Delta-Debugging techniques with MPI programs.

- Bug fix: correctly handle unnamed objects and source file lines.

- Bug fix: allow gdb integration. (fixes gh-24)

---

## v2.1.0 - 2018-11-09

This version is based on Valgrind-3.14.0. (fixes gh-19)

### Added

- Preliminary filtering before Delta-Debugging: only functions performing
  floating-point operations are considered in the search for
  instabilities.

- Multiple variants of the Delta-Debugging algorithm: (fixes gh-14, gh-22)
  - srDDmin: variant of rDDmin, specifically tuned to accomodate for stochastic
    tests
  - drDDmin: variant of rDDmin where a preliminary binary search is performed in
    order to further reduce the search space.

- New reduced-precision backend (`--rounding-mode=float`). This back-end
  emulates the use of single-precision arithmetic for all double-precision
  variables. (fixes gh-11)

### Changed

- Python3 port of `verrou_dd`.


---

## v2.0.0 - 2018-06-19

This version is based on Valgrind-3.13.0.

### Added

- Generation of Valgrind errors for NaN values. This can be useful to debug
  programs in conjunction with vgdb. (fixes gh-4)
  
- Instrumentation of all FP binary instructions, as obtained by any combination of:
  - an operation:     ADD / SUB / MUL / DIV
  - a vector variant: LLO / SSE / AVX2
  - a precision:      single / double
  
- Instrumentation of cast instructions (double -> float).

- Preparation for the common interflop backend interface.

- (Experimental) Parallelism in `verrou_dd`. The number of concurrent threads
  can be set using the `VERROU_DD_NUM_THREADS` environnement variable. (related
  to gh-7)
  
- (Experimental) New DDmin algorithm for `verrou_dd`. Instead of computing a
  maximal set of stable symbols/lines using the DDmax algorithm (and outputting
  the complement), the DDmin algorithm computes the union of minimal sets of
  unstable symbols/lines. It can be activated by setting `VERROU_DD_ALGO=rddmin`
  in the environment.


### Changed

- C++ source files are now compiled using the C++11 standard.

- Fix the LLO instrumentation bug. This solves problems which sometimes happened
  when LLO and real vector instructions were mixed. Known examples of such bugs
  situations include openblas or binaries compiled with the Intel compiler.
  
  The new --vr-unsafe-llo-optim allows keeping the old fast and buggy LLO
  instrumentation.

- Suppression of useless warnings.

- Fix bugs of next_after and next_prev.

- More robust rounding mode (upward, downward, toward_zero) with subnormals.

- Improvement of tests and unit test (with UCB references).

- Usability improvements of verrou_dd. There is no need for absolute paths to
  argument scripts anymore. Also, error messages are now more readable. (related
  to gh-7)

- Increase the max. size of symbol names in exclude files. New limit is set to
  4096 characters. (fixes gh-6)


---

## v1.1.0 - 2017-06-19

This version is based on Valgrind-3.13.0.

### Added

- Command-line option `--vr-seed` allows setting the pRNG seed in order to
  reproduce results in `random` and `average` rounding modes.


---

## v1.0.0 - 2017-05-19

This version is based on Valgrind-3.12.0.

### Added

- Continuous integration using the Travis system.
- Improve Delta-Debugging customization through environment variables.

### Changed

- There is no need anymore for an external, statically compiled libc/libm.


---

## v0.9.0 - 2017-03-31

This is the first released version of Verrou. It is based on Valgrind-3.10.1,
which supports the following system configurations:

- `gcc`, versions 3.x to 5.x
- `clang`, versions 2.9 to 4.x
- `glibc`, versions 2.2 to 2.20
