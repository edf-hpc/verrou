
import sys
import re
import gen_config
import rounding_tool
from pathlib import Path
import copy

class postConfig(gen_config.gen_config):

    def __init__(self, argv, environ,config_keys=["POST"]):
        super().__init__(argv,environ, config_keys)

        self.normalize()
        self.check_instr_tab()
        self.check_trace_file()

    def registerOptions(self):
        self.addRegistry("nbRUN",      "int", "NRUNS",        ["--nruns="],           5)
        self.addRegistry("maxNbPROC",  "int", "NUM_THREADS",  ["--num-threads="],  None)
        self.addRegistry("ddQuiet",   "bool", "QUIET",        ["--quiet"],        False)
        self.addRegistry("rep",     "string", "REP",          ["--rep="], "dd.line", "rep_exists")
        self.addRegistry("sub_rep", "string", "CONFIGURATION",["--sub-rep=","--configuration="],  [] , "rep_exists", additive=True)
        self.addRegistry("instr"  , "string", "INSTR",        ["--instr="],   [] , additive=True)
        self.addRegistry("rounding", "string", "ROUNDING_LIST", ["--rounding=","#--rounding-list=","#--rounding-mode"] , [], additive=True,
                         docStr="rounding mode list (coma separated) [default rounding in run.sh]",
                         suggestionForComaList= rounding_tool.roundingDetTabWithFloatPrefix + rounding_tool.roundingNonDetTabWithFloatPrefix + ["mca-rr-53-24", "mca-pb-53-24", "mca-mca-53-24"]+rounding_tool.vprecSuggestion())
        self.addRegistry("trace_bin",     "bool",   "TRACE_BIN",         ["--trace-bin"], False)
        self.addRegistry("trace_pattern", "string", "TRACE_PATTERN",     ["--trace-pattern="], [], additive=True)
        self.addRegistry("trace_file",    "string", "TRACE_FILE",        ["--trace-file="],    None)
        self.addRegistry("trace_file_exclude",    "string", "TRACE_FILE_EXCLUDE",        ["--trace-file-exclude="],    None)
        self.addRegistry("trace_type",    "string", "TRACE_TYPE",        ["--trace-type="], "bb_cover", ["bb_cover","back_cover"])
        self.addRegistry("trace_clean",   "string", "TRACE_CLEAN_POLICY",["--trace-clean-policy="], "gz", ["none", "gz","clean"])
        self.addRegistry("trace_gen_local", "bool",  "TRACE_GEN_LOCAL",   ["--trace-gen-local"], False)
        self.addRegistry("postSeed",         "int",    "SEED",              ["--seed="], None, None)
        self.addRegistry("count_denorm",   "bool",  "COUNT_DENORM", ["--count-denorm"],False)
        self.addRegistry("ioMatchHeaderFile", "string", "IOMATCH_HEADER", ["--IOmatch-header="], None, "file_exists")
        self.addRegistry("ioMatchVerbose", "int",    "IOMATCH_VERBOSE",["--IOmatch-verbose="], 2, None)

    def usageCmd(self):
        print("Usage: "+ Path(sys.argv[0]).name + " [options] runScript cmpScript")
        print(self.get_EnvDoc())

        print("Valid rounding modes are:")
        print("\t",  ",".join(rounding_tool.roundingDetTabWithoutFloatPrefix  ))
        print("\t",  ",".join(rounding_tool.roundingNonDetTabWithoutFloatPrefix  ))
        print("\t",  ",".join(["mca-rr-53-24", "mca-pb-53-24", "mca-mca-53-24"]) , "(53 and 24 can be modified)")
        print("\t rounding mode can be prefixed by \"float_\"")
        print("\t det is an alias to "+",".join( [x for x in rounding_tool.roundingDetTabWithoutFloatPrefix if not x in ["float","ftz","daz","dazftz","native"] ] ))
        print("\t no_det is an alias to "+",".join(["random","nearness", "prandom"]))


    def normalize(self):
        self.normalizeIOMatchHeader()
        self.rep=Path(self.rep).absolute()
        if self.trace_file!=None:
            self.trace_file=Path(self.trace_file).absolute()
        if self.trace_file_exclude!=None:
            self.trace_file_exclude=Path(self.trace_file_exclude).absolute()
        for r in self.rounding:
            if "," in r:
                splitR=r.split(",")
                self.rounding.remove(r)
                self.rounding+=splitR

        if "det" in self.rounding:
            self.rounding.remove("det")
            self.rounding+=[x for x in rounding_tool.roundingDetTabWithoutFloatPrefix if not x in ["float","ftz","daz","dazftz","native"] ]
        if "no_det" in self.rounding:
            self.rounding.remove("no_det")
            self.rounding+=["random","nearness", "prandom"]

        #check valid rounding
        for avgCandidat in copy.copy(self.rounding):
            if "average" in avgCandidat:
                newRounding=avgCandidat.replace("average","nearness")
                if rounding_tool.roundingToEnvVar(newRounding,failure=False):
                    self.rounding.remove(avgCandidat)
                    if not (newRounding in self.rounding):
                        self.rounding+=[newRounding]
                    print("WARNING: %s is deprecated use %s instead"%(avgCandidat, newRounding))
                else:
                    rounding_tool.roundingToEnvVar(avgCandidat,failure=True)
            else:
                rounding_tool.roundingToEnvVar(avgCandidat,failure=True)


        if len(self.exec_arg)==2:
            self.runScript=self.exec_arg[0]
            self.cmpScript=self.exec_arg[1]
        else:
            self.usageCmd()
            self.failure()

    def normalizeIOMatchHeader(self):
        self.shiftMatch=0
        if self.ioMatchHeaderFile==None:
            self.ioMatchHeader=""
        else:
            lines=(open(self.ioMatchHeaderFile)).readlines()
            lines=[line.replace("\n","") for line in lines]
            error=False
            for line in lines:
                if not ":" in line:
                    print("IOMatch header need a : separator")
                    error=True
                    break
                if line.startswith("bmatch:"):
                    self.shiftMatch+=1
                    continue
                if line.startswith("cmatch:"):
                    self.shiftMatch+=1
                    continue
                if line.startswith("apply: ") or line.startswith("post-apply: "):
                    value=line.split(" ")[1].replace("\n","")
                    correctValueTab=["nop","panic","exit", "nb_instr",
                                     "display_counter","dump_cover", "backtrace"]
                    if value in correctValueTab:
                        continue
                    else:
                        error=True
                        print("IOMatch header : invalid value : ", value )
                        print("value need to be in ", correctValueTab)

                        break
                error=True
                break

            if error:
                print("invalid line: ", line)
                print("%s should be a correct expect header file"%self.iomatchHeaderFile )
                sys.exit(42)

            self.ioMatchHeader="\n".join(lines)

    def check_instr_tab(self):
        for instrConfig in self.instr:
            for instr in instrConfig.split(","):
                validInstrTab=["add","sub", "mul","div", "mAdd", "mSub", "sqrt","conv"]
                if instr not in validInstrTab:
                    print("%s is not a valid instr configuration."%(instr))
                    print("%s should be a coma separated list of element of %s"%(instrConfig, str(validInstrTab)))
                    self.usageCmd()
                    self.failure()

    def check_trace_file(self):
        if self.trace_file !=None and (self.trace_pattern!=[] or self.trace_bin):
            print("--trace_file is incompatible with trace_pattern and trace_bin option")
            self.failure()
        if self.trace_file_exclude!=None and not self.get_trace():
            print("Warning: --trace-file-exclude is ignored without trace (--trace-file, --trace-pattern or --trace-bin)")

        """Basic check : not valid file could sucessed"""
        for traceFile in [self.trace_file, self.trace_file_exclude]:
            if traceFile==None:
                continue
            numLine=0
            for line in (open(traceFile)).readlines():
                numLine+=1
                spline=line.strip()
                if spline.startswith("#") or spline=="":
                    continue
                if not (" " in spline) and not("\t" in spline):
                    print("%s is not a valid trace file"%(traceFile))
                    print("%s line %i is not valid"%(spline, numLine))
                    self.usageCmd()
                    self.failure()

#accessors
    def get_maxNbPROC(self):
        return self.maxNbPROC

    def get_nbRUN(self):
        return self.nbRUN

    def get_quiet(self):
        return self.ddQuiet

    def get_runScript(self):
        return self.runScript

    def get_cmpScript(self):
        return self.cmpScript

    def get_rep(self):
        return self.rep

    def get_rep_sub_rep(self):
        if self.sub_rep==[]:
            self.saveParam(self.rep / "cmd_post.last")
            return {self.rep:self.findDDmin(self.rep)}
        else:
            res={}
            for sub_rep in self.sub_rep:
                sub_rep=Path(sub_rep).absolute()
                rep=sub_rep.parent
                if rep in res:
                    res[rep]+=[sub_rep]
                else:
                    if (rep /"ref").is_dir():
                        res[rep]=[sub_rep]
                    else:
                        print("sub_rep %s is not a valid"%(sub_rep))
                        self.usageCmd()
                        self.failure()
            for rep in res:
                self.saveParam(rep / "cmd_post.last")
            return res
    def get_instr(self):
        if self.instr==[]:
            return [""]
        else:
            return self.instr

    def getNonDetTab(self):
        if self.rounding==[]:
            return [""]
        return rounding_tool.filterNonDetTab(self.rounding)

    def getDetTab(self):
        return rounding_tool.filterDetRoundingTab(self.rounding)

    def get_trace_bin(self):
        return self.trace_bin

    def get_trace_pattern(self):
        return self.trace_pattern

    def get_trace_file(self):
        return self.trace_file

    def get_trace_file_exclude(self):
        return self.trace_file_exclude

    def get_trace_type(self):
        return self.trace_type

    def get_trace_gen_local(self):
        return self.trace_gen_local

    def get_trace_compress(self):
        return (self.trace_clean in ["clean","gz"])

    def get_trace_clean_intermediate(self):
        return (self.trace_clean in ["clean"])

    def get_trace(self):
        if self.trace_bin==True:
            return True
        if self.trace_pattern!=[]:
            return True
        if self.trace_file!=None:
            return True
        return False

    def get_count_denorm(self):
        return self.count_denorm

    def get_ioMatchHeader(self):
        return self.ioMatchHeader

    def get_ioMatchHeaderShift(self):
        return self.shiftMatch

    def getIoMatchVerbose(self):
        return self.ioMatchVerbose

    def findDDmin(self, rep):
        ddminList =[x.absolute() for x in  rep.glob("ddmin*") if re.match("^ddmin[0-9]+$",x.name) if x.is_symlink()]
        ddminList+=[x.absolute()  for x in [Path(rep) / relX for relX in ["rddmin-cmp","FullPerturbation","NoPerturbation"]]
                    if x.is_dir() and x.is_symlink()]
        return ddminList


    def getSeed(self):
        if self.postSeed==None:
            return None
        else:
            return int(self.postSeed)
