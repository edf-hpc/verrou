#!/usr/bin/env python3

# This file is part of Verrou, a FPU instrumentation tool.
# Copyright (C) 2026 EDF
#   B. Lathuilière <bruno.lathuiliere@edf.fr>
# License: GNU General Public License version 3 or later (see vr_clo.c).

"""Declarative table of the options of the verrou tool: the only place where
an option is defined.

Generated from this table (generateClo.py):
- the parsing of the options (vr_process_clo) and of the equivalent
  environment variables (vr_env_clo): vr_gen_clo.h, at build time ;
- the verrou part of the bash completion (bash_completion_valgrind),
  checked by the unit tests ;
- the options and environment variables of the inventory of the interfaces
  (docs/interfaces/gen_inventory.py).

The documentation of the options stays in docs/vr-manual.xml (vr_clo.txt,
the help of --help, is generated from it by docs/update-vr-clo); the
inventory lists the differences between the documented and the parsed
options.

Kinds of options (the parsing macros of pub_tool_options.h):
- Bool(name, target or code): --name=yes|no, the value in bool_val ;
  consts=(on, off): the constants assigned to the target instead ;
- Int(name, target): --name=<integer> ;
- Str(name, code): --name=<string>, the value in str ;
- Enum(name, target, values): --name=<value>, target = constant of the
  value, then the code of the value ;
- USet(name, target, values): --name=<v1,v2,...>, target[constant] = True
  for each value of the set (the set as a bit field in setResult).

Kinds of file names (--name=<string>, expanded by vr_expand_file_name:
%p, %q{VAR}, relative to the initial working directory):
- InFile(name, load): file read at the option, load is the code which
  reads the expanded name file ;
- OutFile(name, target): file written at the end of the process, target =
  its expanded name, expanded again in the child of a fork ;
- Path(name, target, complete): file or directory used later, target = its
  expanded name.

No option is dynamic (VG_*_CLO: the command line only, not changed at run
time by the v.clo command of gdbserver): the configuration is used at the
initialization. The environment variables are processed as the command line
(vr_post_clo_init).

Common arguments:
- env: environment variable equivalent to the option (VERROU_*) ;
- flag: variable set to True when the option is given ;
- complete: bash completion of the value ("file", "dir"), when it is not
  given by the kind.

The options are tried in the order of the table.
"""


class Option:
    def __init__(self, kind, name, env=None, complete=None, flag=None):
        assert name.startswith("--") and "=" not in name, name
        self.kind = kind
        self.name = name
        self.env = env
        self.complete = complete
        self.flag = flag

    def with_flag(self, code):
        if self.flag is None:
            return code
        return (code + "\n" if code else "") + "%s = True;" % self.flag


class Bool(Option):
    def __init__(self, name, target=None, code=None, consts=None, **kw):
        Option.__init__(self, "bool", name, **kw)
        assert (target is None) != (code is None), name
        if code is None:
            value = "bool_val" if consts is None else "bool_val ? %s : %s" % consts
            code = "%s = %s;" % (target, value)
        self.code = self.with_flag(code)


class Int(Option):
    def __init__(self, name, target, **kw):
        Option.__init__(self, "int", name, **kw)
        self.target = target


class Str(Option):
    def __init__(self, name, code, **kw):
        Option.__init__(self, "str", name, **kw)
        self.code = self.with_flag(code)


def expand(name):
    return 'vr_expand_file_name("%s", str)' % name


class InFile(Str):
    def __init__(self, name, load, **kw):
        Str.__init__(self, name, "HChar* file = %s;\n%s;\nVR_(free)(file);" % (expand(name), load),
                     complete="file", **kw)


class OutFile(Str):
    def __init__(self, name, target, **kw):
        Str.__init__(self, name, 'vr_expand_output_file_name(&%s, "%s", str);' % (target, name),
                     complete="file", **kw)


class Path(Str):
    def __init__(self, name, target, complete, **kw):
        assert complete in ("file", "dir"), name
        Str.__init__(self, name, "%s = %s;" % (target, expand(name)), complete=complete, **kw)


class Value:
    """value of an Enum: constant assigned to the target, then code ;
    deprecated: the value to use instead (warning, not completed)"""
    def __init__(self, value, const, code=None, deprecated=None):
        self.value = value
        self.const = const
        self.code = code
        self.deprecated = deprecated
        if deprecated is not None:
            assert code is None
            self.code = ('VR_(umsg)("WARNING: %s is deprecated: use %s instead\\n");'
                         % (value, deprecated))


class Enum(Option):
    def __init__(self, name, target, values, **kw):
        Option.__init__(self, "enum", name, **kw)
        self.target = target
        self.values = [v if isinstance(v, Value) else Value(*v) for v in values]


class USet(Option):
    def __init__(self, name, target, values, **kw):
        Option.__init__(self, "uset", name, **kw)
        self.values = [v for v, _ in values]
        self.code = self.with_flag("\n".join(
            "if (setResult & (1U << %d)) %s[%s] = True;" % (i, target, const)
            for i, (_, const) in enumerate(values)))


VPREC_NOT_COMPILED = """#ifndef USE_VERROU_VPREC
VR_(user_error)("verrou is not compiled with vprec backend enabled\\n");
#endif"""

OPTIONS = [
    # Backend
    Enum("--backend", "vr.backend", env="VERROU_BACKEND", values=[
        ("verrou", "vr_verrou"),
        ("mcaquad", "vr_mcaquad"),
        ("vprec", "vr_vprec", VPREC_NOT_COMPILED),
        ("checkdenorm", "vr_checkdenorm")]),

    # Perturbation of the floating-point operations
    Enum("--rounding-mode", "vr.roundingMode", env="VERROU_ROUNDING_MODE", values=[
        ("random", "VR_RANDOM"),
        ("random_det", "VR_RANDOM_DET"),
        ("random_comdet", "VR_RANDOM_COMDET"),
        ("random_scomdet", "VR_RANDOM_SCOMDET"),
        ("random_instr", "VR_RANDOM_INSTR"),
        ("sr_monotonic", "VR_SR_MONOTONIC"),
        ("sr_smonotonic", "VR_SR_SMONOTONIC"),
        ("nearness", "VR_NEARNESS"),
        Value("average", "VR_NEARNESS", deprecated="nearness"),
        ("nearness_det", "VR_NEARNESS_DET"),
        Value("average_det", "VR_NEARNESS_DET", deprecated="nearness_det"),
        ("nearness_comdet", "VR_NEARNESS_COMDET"),
        Value("average_comdet", "VR_NEARNESS_COMDET", deprecated="nearness_comdet"),
        ("nearness_scomdet", "VR_NEARNESS_SCOMDET"),
        Value("average_scomdet", "VR_NEARNESS_SCOMDET", deprecated="nearness_scomdet"),
        ("prandom", "VR_PRANDOM"),
        ("prandom_det", "VR_PRANDOM_DET"),
        ("prandom_comdet", "VR_PRANDOM_COMDET"),
        ("nearest", "VR_NEAREST"),
        ("upward", "VR_UPWARD"),
        ("downward", "VR_DOWNWARD"),
        ("toward_zero", "VR_ZERO"),
        ("away_zero", "VR_AWAY_ZERO"),
        ("farthest", "VR_FARTHEST"),
        ("float", "VR_FLOAT"),
        ("native", "VR_NATIVE"),
        ("ftz", "VR_FTZ"),
        ("daz", "VR_DAZ"),
        ("dazftz", "VR_DAZFTZ")]),
    Enum("--libm-noinst-rounding-mode", "vr.roundingModeNoInst",
         env="VERROU_LIBM_NOINST_ROUNDING_MODE", values=[
             ("nearest", "VR_NEAREST"),
             ("native", "VR_NATIVE")]),
    Enum("--prandom-update", "vr.prandomUpdate", env="VERROU_PRANDOM_UPDATE", values=[
        ("func", "VR_PRANDOM_UPDATE_FUNC"),
        ("none", "VR_PRANDOM_UPDATE_NONE")]),
    Str("--prandom-pvalue", env="VERROU_PRANDOM_PVALUE", code="""\
vr.prandomFixedInitialValue=VR_(strtod)(str, NULL);
if(vr.prandomFixedInitialValue<0 ||  vr.prandomFixedInitialValue>1){
  VR_(user_error)("pvalue has to be between 0 and 1\\n");
}"""),
    Bool("--float", "vr.float_conv", env="VERROU_FLOAT"),
    Bool("--unfused", "vr.unfused", env="VERROU_UNFUSED"),

    # Backend mcaquad
    Int("--mca-precision-double", "vr.mca_precision_double", env="VERROU_MCA_PRECISION_DOUBLE"),
    Int("--mca-precision-float", "vr.mca_precision_float", env="VERROU_MCA_PRECISION_FLOAT"),
    Enum("--mca-mode", "vr.mca_mode", env="VERROU_MCA_MODE", values=[
        ("rr", "MCAMODE_RR"),
        ("pb", "MCAMODE_PB"),
        ("mca", "MCAMODE_MCA"),
        ("ieee", "MCAMODE_IEEE")]),

    # Backend checkdenorm
    Bool("--check-denorm", "vr.checkDenorm"),

    # Instrumented operations
    USet("--vr-instr", "vr.instr_op", [
        ("add", "VR_OP_ADD"),
        ("sub", "VR_OP_SUB"),
        ("mul", "VR_OP_MUL"),
        ("div", "VR_OP_DIV"),
        ("mAdd", "VR_OP_MADD"),
        ("mSub", "VR_OP_MSUB"),
        ("conv", "VR_OP_CONV"),
        ("sqrt", "VR_OP_SQRT")], env="VERROU_INSTR"),

    # Backend checkcancellation
    Bool("--check-cancellation", "vr.checkCancellation"),
    Int("--cc-threshold-double", "vr.cc_threshold_double"),
    Int("--cc-threshold-float", "vr.cc_threshold_float"),

    # NaN, Inf and max float
    Bool("--check-nan", "vr.checknan"),
    Bool("--check-inf", "vr.checkinf"),
    Bool("--check-max-float", "vr.checkFloatMax"),

    # Instrumented vectorizations and precisions
    Bool("--vr-instr-scalar", "vr.instr_vec[VR_VEC_SCAL]"),
    Bool("--vr-instr-llo", "vr.instr_vec[VR_VEC_LLO]"),
    Bool("--vr-instr-vec2", "vr.instr_vec[VR_VEC_FULL2]"),
    Bool("--vr-instr-vec4", "vr.instr_vec[VR_VEC_FULL4]"),
    Bool("--vr-instr-vec8", "vr.instr_vec[VR_VEC_FULL8]"),
    Bool("--vr-instr-unk", "vr.instr_vec[VR_VEC_UNK]"),
    Bool("--vr-instr-flt", "vr.instr_prec[VR_PREC_FLT]"),
    Bool("--vr-instr-dbl", "vr.instr_prec[VR_PREC_DBL]"),

    # General options
    Bool("--vr-verbose", "vr.verbose"),
    Bool("--count-op", "vr.count", env="VERROU_COUNT_OP"),

    # Instrumentation at start
    Bool("--instr-atstart", "vr.instrument_hard", env="VERROU_INSTR_ATSTART",
         consts=("VR_INSTR_ON", "VR_INSTR_OFF")),
    Bool("--instr-atstart-soft", "vr.instrument_soft", env="VERROU_INSTR_ATSTART_SOFT",
         consts=("VR_INSTR_ON", "VR_INSTR_OFF"), flag="vr.instrument_soft_used"),

    # Exclusion of symbols
    OutFile("--gen-exclude", "vr.excludeFile", env="VERROU_GEN_EXCLUDE", flag="vr.genExcludeBool"),
    InFile("--exclude", "vr_loadExcludeSet(&vr.exclude, file)", env="VERROU_EXCLUDE"),
    Enum("--libm", "vr.excludeDetect", values=[
        ("auto_exclude", "True", "vr.loadInterLibm = False;"),
        ("manual_exclude", "False", "vr.loadInterLibm = False;"),
        ("instrumented", "True", "vr.loadInterLibm = True;")]),
    Enum("--python", "vr.excludePython", values=[
        ("auto_exclude", "True"),
        ("manual_exclude", "False")]),

    # Traces
    InFile("--trace", "vr_loadIncludeExcludeTraceSet(&vr.includeTrace, file)",
           env="VERROU_TRACE", flag="vr.genTrace"),
    InFile("--trace-exclude", "vr_loadIncludeExcludeTraceSet(&vr.excludeTrace, file)",
           env="VERROU_TRACE_EXCLUDE"),
    Enum("--trace-type", "vr.traceType", env="VERROU_TRACE_TYPE", values=[
        ("back_cover", "VR_BACK_COVER"),
        ("bb_cover", "VR_BB_COVER")]),

    # Backtraces
    Path("--gen-backtrace", "vr.genBackTraceRep", "dir", env="VERROU_GEN_BACKTRACE",
         flag="vr.genBackTraceBool"),
    Path("--exclude-backtrace", "vr.backExcludeFile", "file", env="VERROU_EXCLUDE_BACKTRACE",
         flag="vr.useBackTraceBool"),
    Path("--output-trace-rep", "vr.outputTraceRep", "dir", env="VERROU_OUTPUT_TRACE_REP"),

    # Instrumentation of the given source lines only
    OutFile("--gen-source", "vr.includeSourceFile", env="VERROU_GEN_SOURCE",
            flag="vr.genIncludeSource"),
    InFile("--source", "vr.includeSource = vr_loadIncludeSourceList(vr.includeSource, file)",
           env="VERROU_SOURCE", flag="vr.sourceActivated"),
    InFile("--warn-unknown-source",
           "vr.excludeSourceRead = vr_loadIncludeSourceList(vr.excludeSourceRead, file)",
           env="VERROU_WARN_UNKNOWN_SOURCE", flag="vr.sourceExcludeActivated"),

    # Dumps of the cancellations and denormalized numbers
    OutFile("--cc-gen-file", "vr.cancellationDumpFile", flag="vr.dumpCancellation"),
    OutFile("--cdi-gen-file", "vr.denormInputDumpFile", flag="vr.dumpDenormIn"),
    OutFile("--cdo-gen-file", "vr.denormOutputDumpFile", flag="vr.dumpDenormOut"),
    Bool("--count-denorm", "vr.counterDenorm", env="VERROU_COUNT_DENORM"),

    # Seed of the pseudo-random number generator
    Str("--vr-seed", env="VERROU_SEED", code="""\
vr.firstSeed=VR_(strtoull10)(str, NULL);
if(vr.firstSeed==(ULong)(-1)){
  VR_(user_error)("--vr-seed=-1 no taken into account\\n");
}"""),

    Enum("--vr-seed-fork", "vr.seedForkReset", env="VERROU_SEED_FORK", values=[
        ("reset", "True"),
        ("keep", "False")]),
    Enum("--vr-seed-thread", "vr.seedPerThread", env="VERROU_SEED_THREAD", values=[
        ("per-thread", "True"),
        ("shared", "False")]),

    # IOMatch
    Path("--IOmatch-clr", "vr.IOMatchScript", "file", env="VERROU_IOMATCH_CLR",
         flag="vr.useIOMatchCLR"),
    Path("--output-IOmatch-rep", "vr.outputIOMatchRep", "dir", env="VERROU_OUTPUT_IOMATCH_REP"),
    Str("--IOmatch-file-pattern", env="VERROU_IOMATCH_FILE_PATTERN", code="""\
vr.IOMatchFileDescriptor=-1;
vr.outputIOMatchFilePattern = VR_STRDUP(str);"""),

    # Backend vprec
    Int("--vprec-precision-binary64", "vr.vprec_conf.precision_binary64",
        env="VERROU_VPREC_PRECISION_BINARY64"),
    Int("--vprec-precision-binary32", "vr.vprec_conf.precision_binary32",
        env="VERROU_VPREC_PRECISION_BINARY32"),
    Int("--vprec-range-binary64", "vr.vprec_conf.range_binary64",
        env="VERROU_VPREC_RANGE_BINARY64"),
    Int("--vprec-range-binary32", "vr.vprec_conf.range_binary32",
        env="VERROU_VPREC_RANGE_BINARY32"),
    Enum("--vprec-mode", "vr.vprec_conf.mode", env="VERROU_VPREC_MODE", values=[
        ("ob", "vprecmode_ob"),
        ("ib", "vprecmode_ib"),
        ("full", "vprecmode_full"),
        ("ieee", "vprecmode_ieee")]),
    Enum("--vprec-preset", "vr.vprec_conf.preset", env="VERROU_VPREC_PRESET", values=[
        ("binary16", "vprec_preset_binary16"),
        ("fp16", "vprec_preset_binary16"),
        ("binary32", "vprec_preset_binary32"),
        ("fp32", "vprec_preset_binary32"),
        ("bfloat16", "vprec_preset_bfloat16"),
        ("bf16", "vprec_preset_bfloat16"),
        ("tensorfloat", "vprec_preset_tensorfloat"),
        ("tf32", "vprec_preset_tensorfloat"),
        ("fp24", "vprec_preset_fp24"),
        ("PXR24", "vprec_preset_PXR24"),
        ("pxr24", "vprec_preset_PXR24")]),
    Bool("--vprec-daz", "vr.vprec_conf.daz", env="VERROU_VPREC_DAZ"),
    Bool("--vprec-ftz", "vr.vprec_conf.ftz", env="VERROU_VPREC_FTZ"),
]

# Order in which vr_env_clo reads the environment variables (the order of the
# former hand-written list: some variables load files)
ENV_ORDER = [
    "VERROU_ROUNDING_MODE", "VERROU_FLOAT", "VERROU_UNFUSED",
    "VERROU_LIBM_NOINST_ROUNDING_MODE", "VERROU_PRANDOM_UPDATE", "VERROU_PRANDOM_PVALUE",
    "VERROU_INSTR_ATSTART", "VERROU_INSTR_ATSTART_SOFT", "VERROU_EXCLUDE", "VERROU_GEN_EXCLUDE",
    "VERROU_EXCLUDE_BACKTRACE", "VERROU_GEN_BACKTRACE",
    "VERROU_SOURCE", "VERROU_WARN_UNKNOWN_SOURCE", "VERROU_GEN_SOURCE", "VERROU_MCA_MODE",
    "VERROU_BACKEND", "VERROU_MCA_PRECISION_DOUBLE", "VERROU_MCA_PRECISION_FLOAT",
    "VERROU_INSTR",
    "VERROU_TRACE", "VERROU_TRACE_EXCLUDE",
    "VERROU_TRACE_TYPE",
    "VERROU_OUTPUT_TRACE_REP", "VERROU_SEED", "VERROU_SEED_FORK", "VERROU_SEED_THREAD",
    "VERROU_IOMATCH_CLR", "VERROU_OUTPUT_IOMATCH_REP", "VERROU_IOMATCH_FILE_PATTERN",
    "VERROU_COUNT_OP", "VERROU_COUNT_DENORM",
    "VERROU_VPREC_PRECISION_BINARY64", "VERROU_VPREC_RANGE_BINARY64",
    "VERROU_VPREC_PRECISION_BINARY32", "VERROU_VPREC_RANGE_BINARY32",
    "VERROU_VPREC_MODE", "VERROU_VPREC_PRESET",
    "VERROU_VPREC_DAZ", "VERROU_VPREC_FTZ",
]


def env_options():
    """[(environment variable, option)] in the reading order of vr_env_clo"""
    by_env = {o.env: o for o in OPTIONS if o.env is not None}
    assert sorted(by_env) == sorted(ENV_ORDER), set(by_env) ^ set(ENV_ORDER)
    return [(e, by_env[e]) for e in ENV_ORDER]


def check():
    names = [o.name for o in OPTIONS]
    assert len(names) == len(set(names)), "option defined twice"
    envs = [o.env for o in OPTIONS if o.env is not None]
    assert len(envs) == len(set(envs)), "environment variable defined twice"
    env_options()
    for o in OPTIONS:
        if isinstance(o, Enum):
            vals = [v.value for v in o.values]
            assert len(vals) == len(set(vals)), o.name


check()
