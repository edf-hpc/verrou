/*--------------------------------------------------------------------*/
/*--- Verrou: a FPU instrumentation tool.                          ---*/
/*--- This file contains code allowing to apply client request     ---*/
/*--- from an expect script.                                       ---*/
/*---                                             vr_IOMatch_clr.c ---*/
/*--------------------------------------------------------------------*/

/*
   This file is part of Verrou, a FPU instrumentation tool.

   Copyright (C) 2014-2023
     B. Lathuilière <bruno.lathuiliere@edf.fr>

   This program is free software; you can redistribute it and/or
   modify it under the terms of the GNU General Public License as
   published by the Free Software Foundation; either version 3 of the
   License, or (at your option) any later version.

   This program is distributed in the hope that it will be useful, but
   WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
   General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program; if not, write to the Free Software
   Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA
   02111-1307, USA.

   The GNU General Public License is contained in the file COPYING.
*/

#include "vr_main.h"
#include "vr_IOMatch_clr.h"

#include "pub_tool_seqmatch.h"
#include "pub_tool_libcfile.h"

#define STDIN_FILENO 0
#define STDOUT_FILENO 1


static VR_File* vr_IOmatchCLRFileLog;
static VR_File* vr_IOmatchCLRFileStdout;
static VR_File* vr_IOmatchCLRFileFilteredStdout;

#define LINE_SIZEMAX 40000
#define FILTER_SIZEMAX 512


static const HChar vr_defaultKeyStr[]="default: ";
static const SizeT vr_defaultKeyStrSize=sizeof(vr_defaultKeyStr)-1;

static const HChar vr_initKeyStr[]="init: ";
static const SizeT vr_initKeyStrSize=sizeof(vr_initKeyStr)-1;

static const HChar vr_postinitKeyStr[]="post-init: ";
static const SizeT vr_postinitKeyStrSize=sizeof(vr_postinitKeyStr)-1;


static const HChar vr_filterLineExecKeyStr[]="filter_line_exec: ";
static const SizeT vr_filterLineExecKeyStrSize=sizeof(vr_filterLineExecKeyStr)-1 ;

static const HChar vr_cmatchKeyStr[]= "cmatch: ";
static const SizeT vr_cmatchKeyStrSize=sizeof(vr_cmatchKeyStr)-1;

static const HChar vr_bmatchKeyStr[]= "bmatch: ";
static const SizeT vr_bmatchKeyStrSize=sizeof(vr_bmatchKeyStr)-1;


static const HChar vr_applyKeyStr[]=  "apply: ";
static const SizeT vr_applyKeyStrSize=sizeof(vr_applyKeyStr)-1;

static const HChar vr_postApplyKeyStr[]=  "post-apply: ";
static const SizeT vr_postApplyKeyStrSize=sizeof(vr_postApplyKeyStr)-1;


static const HChar vr_ignoreEmptyLineKeyStr[]=  "ignore-empty-line: ";
static const SizeT vr_ignoreEmptyLineKeyStrSize=sizeof(vr_ignoreEmptyLineKeyStr)-1;


static Bool ignoreEmptyLine=True;

static const HChar vr_verboseKeyStr[]=  "verbose: ";
static const SizeT vr_verboseKeyStrSize=sizeof(vr_verboseKeyStr)-1;

static const HChar vr_logLevelKeyStr[]=  "log-level: ";
static const SizeT vr_logLevelKeyStrSize=sizeof(vr_logLevelKeyStr)-1;

static const HChar vr_nbMatchMaxKeyStr[]=  "nb-match-max: ";
static const SizeT vr_nbMatchMaxKeyStrSize=sizeof(vr_nbMatchMaxKeyStr)-1;

static const HChar vr_permutableBmatchIndexesKeyStr[]=  "permutable-bmatch-indexes: ";
static const SizeT vr_permutableBmatchIndexesKeyStrSize=sizeof(vr_permutableBmatchIndexesKeyStr)-1;


static const HChar vr_dumpStdoutKeyStr[]=  "dump-stdout:";//no space : no param
static const SizeT vr_dumpStdoutKeyStrSize=sizeof(vr_dumpStdoutKeyStr)-1;
static Bool vr_dumpStdout=False;

static const HChar vr_dumpFilteredStdoutKeyStr[]=  "dump-filtered-stdout:";//no space : no param
static const SizeT vr_dumpFilteredStdoutKeyStrSize=sizeof(vr_dumpFilteredStdoutKeyStr)-1;
static Bool vr_dumpFilteredStdout=False;


#define DEFAULT_MAX 10
#define DEFAULT_SIZE_MAX 30
static HChar vr_applyDefault[DEFAULT_MAX][DEFAULT_SIZE_MAX];
static SizeT vr_nbDefault=0;

static HChar vr_applyInit[DEFAULT_MAX][DEFAULT_SIZE_MAX];
static SizeT vr_nbInit=0;

static HChar vr_applypostInit[DEFAULT_MAX][DEFAULT_SIZE_MAX];
static SizeT vr_nbpostInit=0;
static SizeT vr_countPostInit=0;

static SizeT vr_nb_match_max=100; // not const

#define APPLY_PER_MATCH_MAX 5
#define POST_APPLY_PER_MATCH_MAX 2
#define MATCH_SIZE_MAX 30

typedef struct vr_match_data {
   HChar* match_pattern;
   Bool  is_break_match_pattern;
   Bool  is_exact_match_pattern;
   SizeT count_match;
   HChar apply_match[APPLY_PER_MATCH_MAX][MATCH_SIZE_MAX];
   SizeT nb_apply_match;
   HChar post_apply_match[POST_APPLY_PER_MATCH_MAX][MATCH_SIZE_MAX];
   SizeT nb_post_apply_match;
} vr_match_data_t;

static vr_match_data_t* vr_match_tab=NULL;
static SizeT vr_nbMatch=0;
static SizeT vr_reorgBegin=1;
static SizeT vr_reorgEnd=0;
static SizeT vr_lastReorgMatch=0;

static inline void vr_allocate_match_if_needed(void){
   if(vr_match_tab==NULL){
      vr_match_tab=VR_(malloc)("vr_allocate_match_if_needed", vr_nb_match_max*sizeof(vr_match_data_t));
      if(vr_match_tab==NULL){
         VR_(tool_panic)("vr_IOmatch_clr : allocation failed");
      }
   }
}


static Int previousMatchIndex=-1;

static HChar* vr_IOmatch_CmdLine =NULL;
static HChar* vr_writeLineBuff =NULL;
static HChar* vr_writeLineBuffCurrent =NULL;

static Bool vr_filter=False;
static HChar vr_filter_cmd[FILTER_SIZEMAX];
static Int filter_fdin[2];
static Int filter_fdout[2];
static Int filter_pid;
static HChar* vr_filtered_buff;
#define ARGV_FILTER_MAX 10
static const HChar *argvFiltered[ARGV_FILTER_MAX];


static const HChar nopStr[]="nop";
static const HChar emptyStr[]="";
static const HChar defaultStr[]="default";
static const HChar initStr[]="init";
static const HChar postinitStr[]="post-init";
static const HChar stopStr[]="stop";
static const HChar startStr[]="start";
static const HChar stopSoftStr[]="stop_soft";
static const HChar startSoftStr[]="start_soft";
static const HChar displayCounterStr[]="display_counter";
static const HChar nbInstrStr[]="nb_instr";
static const HChar resetCounterStr[]="reset_counter";
static const HChar dumpCoverStr[]="dump_cover";
static const HChar panicStr[]="panic";
static const HChar exitStr[]="exit";
static const HChar denormCounterStr[]="print_denorm_counter";
static const HChar resetDenormCounterStr[]="reset_denorm_counter";
static const HChar backtraceStr[]="backtrace";

typedef enum {nopKey=0, emptyKey, defaultKey, initKey, postinitKey, stopKey, startKey, stopSoftKey, startSoftKey,displayCounterKey, nbInstrKey, resetCounterKey, dumpCoverKey, panicKey, exitKey, denormCounterKey,resetDenormCounterKey,backtraceKey} Vr_applyKey;
static const SizeT actionNumber=18;
static const HChar* actionStrTab[]={nopStr, emptyStr, defaultStr, initStr, postinitStr, stopStr, startStr, stopSoftStr, startSoftStr, displayCounterStr, nbInstrStr, resetCounterStr, dumpCoverStr, panicStr, exitStr, denormCounterStr, resetDenormCounterStr,backtraceStr};
static SizeT actionSizeTab[]={sizeof(nopStr), sizeof(emptyStr),sizeof(defaultStr), sizeof(initStr),  sizeof(postinitStr), sizeof(stopStr), sizeof(startStr),sizeof(stopSoftStr), sizeof(startSoftStr), sizeof(displayCounterStr), sizeof(nbInstrStr), sizeof(resetCounterStr), sizeof(dumpCoverStr),sizeof(panicStr),sizeof(exitStr), sizeof(denormCounterStr), sizeof(resetDenormCounterStr),sizeof(backtraceStr)};

//Bool actionRequireCacheCleanTab[]={False, False, False, False, False, True, True, False, False, False, False, False, False };

static UInt IOMatch_verbose=1;
static UInt IOMatch_log_level=1;

static Vr_applyKey vr_CmdToEnum(const HChar* cmd){

  for(SizeT i=0 ; i< actionNumber; i++){
    if(VR_(strncmp)(cmd, actionStrTab[i],actionSizeTab[i])==0){
      return i;
    }
  }
  VR_(umsg)("vr_CmdToEnum unknown cmd : |%s|\n", cmd);
  VR_(tool_panic)("invalid IOMatch script");
}

static
Bool vr_valid_apply_cmd(const HChar* cmd){
   /*Function to known if a cmd is valid : useful to get fast error with cmd error for default*/
   Bool res=False;
   for(SizeT i=0 ; i< actionNumber; i++){
     res= res || (VR_(strncmp)(cmd, actionStrTab[i],actionSizeTab[i])==0);
   }
   return res;
}


static void vr_IOMatch_strcpy(HChar* dst, const HChar* src, SizeT size, const HChar* what);
static void vr_IOMatch_strcpy(HChar* dst, const HChar* src, SizeT size, const HChar* what){
   /*strncpy does not 0-terminate a truncated string : refuse too long strings instead*/
   if(VR_(strlen)(src) >= size){
      VR_(umsg)("%s too long (max %lu chars) : %s\n", what, size-1, src);
      VR_(tool_panic)("vr_IOmatch_clr : IOMatch script value too long");
   }
   VR_(strcpy)(dst, src);
}

/*to avoid side effect we duplicate the code of get_char and get_line*/

#define my_assert(expr)                                                 \
  ((void) (LIKELY(expr) ? 0 :                                           \
           (VR_(assert_fail) (/*isCore*/True, #expr,                    \
                              __FILE__, __LINE__, __PRETTY_FUNCTION__,  \
                              ""),                                      \
                              0)))

#define my_assert2(expr, format, args...)                               \
  ((void) (LIKELY(expr) ? 0 :                                           \
           (VR_(assert_fail) (/*isCore*/True, #expr,                    \
                              __FILE__, __LINE__, __PRETTY_FUNCTION__,  \
                              format, ##args),                          \
                              0)))




/*Remarks : get_char and VR_(get_line) are reimplemented because of a side-effect
of VR_(get_line) which implies to fully read a file before to read an other. Moreover VR_(get_line)
has specificities for suppression file

*/

static Int my_get_char ( Int fd, HChar* out_buf )
{
   Int r;
   static HChar buf[256];
   static Int buf_size = 0;
   static Int buf_used = 0;
   my_assert(buf_size >= 0 && buf_size <= sizeof buf);
   my_assert(buf_used >= 0 && buf_used <= buf_size);
   if (buf_used == buf_size) {
      r = VR_(read)(fd, buf, sizeof buf);
      if (r < 0) return r; /* read failed */
      my_assert(r >= 0 && r <= sizeof buf);
      buf_size = r;
      buf_used = 0;
   }
   if (buf_size == 0)
     return 0; /* eof */
   my_assert(buf_size >= 0 && buf_size <= sizeof buf);
   my_assert(buf_used >= 0 && buf_used < buf_size);
   *out_buf = buf[buf_used];
   buf_used++;
   return 1;
}


// Get a non blank non comment line.
// Returns True if eof.
static Bool get_fullnc_line ( Int fd, HChar** bufpp)
{
   // VR_(get_line) adapted
   HChar* buf  = *bufpp;

   //Loop over the line until valid line
   while (True) {
      HChar  ch=0;
      SizeT  n; //error of my_get_char
      SizeT i;  // index for characters buffer
      Bool isBlank=True;

      /* Now, read the line into buf. */
      i = 0;

      //Loop over the char until end of line
      while (True) {
         n = my_get_char(fd, &ch);

         if (n <= 0){
            if(i==0 || buf[0]=='#' || isBlank){
               return True;
            }else{
               buf[i] = 0;
               return False;
            }
         }
         if (i > 0 && i == LINE_SIZEMAX-1) {
            VR_(umsg)("too large line\n");
            VR_(exit)(1);
         }

         if (ch == '\n'){
            buf[i]=0;
            break;
         }else{
            buf[i] = ch;
            buf[i+1] = 0;
         }
         if( (ch!=' ') && ((ch!='\t'))){
            isBlank=False;
         }
         i++;
      }
      /* Ok, we have a line.  If a non-comment line, return.
         If a comment line, start all over again. */
      if ( (buf[0] != '#') && (isBlank==False) ){
         return False;
      }
   }
}


inline static Bool vr_containWildCard(const HChar* matchString){
   int i=0;
   while(matchString[i]!=(HChar)0){
      if(matchString[i]=='*' || matchString[i]=='?'){
         return True;
      }
      i++;
   }
   return False;
}

inline static Bool vr_string_match(SizeT matchIndex, const HChar* filtered_line){
   if(vr_match_tab[matchIndex].is_exact_match_pattern){
      return (VR_(strcmp)(vr_match_tab[matchIndex].match_pattern,filtered_line)==0);
   }else{
      return VR_(string_match)(vr_match_tab[matchIndex].match_pattern,filtered_line);
   }
}


inline static void vr_close_filter(void){
   char msgEnd[]="";
   VR_(write)(filter_fdin[1], msgEnd, 1);

   VR_(close)(filter_fdout[0]);
   VR_(close)(filter_fdin[1]);
   VR_(waitpid)(filter_pid, NULL, 0);

   VR_(free)(vr_filtered_buff);
}

static void vr_applyCmd(Vr_applyKey key, const HChar* cmd,  Bool noIntrusiveOnly){
  if(IOMatch_verbose>2){
     VR_(umsg)("vr_applyCmd : %s\n", cmd);
  }
  switch(key){
  case nopKey:
    return;
  case emptyKey:
    return;
  case defaultKey:
    VR_(tool_panic)("default treated before");
    return;
  case initKey:
    VR_(tool_panic)("init treated before");
    return;
  case postinitKey:
    VR_(tool_panic)("postinit treated before");
    return;
  case stopKey:
    if(noIntrusiveOnly){
      vr.instrument_hard = False;
    }else{
      vr_set_instrument_state ("IO Match CLR", False, True);
    }
    if( IOMatch_log_level>0 ){
       VR_(fprintf)(vr_IOmatchCLRFileLog,"apply: stop\n");
    }
    return;
  case startKey:
    if(noIntrusiveOnly){
      vr.instrument_hard = True;
    }else{
      vr_set_instrument_state ("IO Match CLR", True, True);
    }
    if( IOMatch_log_level>0 ){
       VR_(fprintf)(vr_IOmatchCLRFileLog,"apply: start\n");
    }
    return;
  case stopSoftKey:
    vr_set_instrument_state ("IO Match CLR", False, False);
    if( IOMatch_log_level>0 ){
       VR_(fprintf)(vr_IOmatchCLRFileLog,"apply: stop soft\n");
    }
    return;
  case startSoftKey:
    vr_set_instrument_state ("IO Match CLR", True, False);
    if( IOMatch_log_level>0 ){
       VR_(fprintf)(vr_IOmatchCLRFileLog,"apply: start soft\n");
    }
    return;
  case displayCounterKey:
    vr_ppOpCount();
    if( IOMatch_log_level>0 ){
       VR_(fprintf)(vr_IOmatchCLRFileLog,"apply: display_counter\n");
    }
    return;
  case nbInstrKey:
    {
     UInt nbInstr=vr_count_fp_instrumented();
     if( IOMatch_log_level>0 ){
        VR_(fprintf)(vr_IOmatchCLRFileLog,"fp_instr: %u\n", nbInstr );
     }
     return;
    }
  case resetCounterKey:
     vr_resetCount();
     return;
  case dumpCoverKey:
    {
      SizeT ret;
      ret=vr_dumpCov();
      if( IOMatch_log_level>0 ){
         VR_(fprintf)(vr_IOmatchCLRFileLog,"apply: dump_cover : %lu\n", ret);
      }
      return;
    }
  case denormCounterKey:
     vr_print_denorm_counter();
     return;
  case resetDenormCounterKey:
     vr_reset_denorm_counter();
     return;
  case backtraceKey:
     VG_(get_and_pp_StackTrace)(VG_(get_running_tid)(), VG_(clo_backtrace_size));
     return;
  case panicKey:
      VR_(fprintf)(vr_IOmatchCLRFileLog, "apply: panic\n");
      VR_(tool_panic)("apply: panic");
  case exitKey:
      if( IOMatch_log_level>0 ){
          VR_(fprintf)(vr_IOmatchCLRFileLog, "apply: exit\n");
      }
      if(vr_filter){
         vr_close_filter();
      }
      VR_(exit)(1);
  }
  VR_(umsg)("vr_applyCmd :  unknown cmd : |%s|\n", cmd);
  VR_(exit)(1);
}




static
void vr_IOmatch_apply_clr(const HChar* cmd, Bool noIntrusiveOnly){
   if(IOMatch_verbose>2){
      VR_(umsg)("vr_IOmatch_apply_clr: %s\n",cmd);
   }

  Vr_applyKey key=vr_CmdToEnum(cmd);

  if(key==initKey){
    for(SizeT i=0; i< vr_nbInit;i++){
      Vr_applyKey keyInit=vr_CmdToEnum(vr_applyInit[i]);
      vr_applyCmd(keyInit,vr_applyInit[i], noIntrusiveOnly);
    }
    return;
  }
  if(key==postinitKey){
    for(SizeT i=0; i< vr_nbpostInit;i++){
      Vr_applyKey keypostInit=vr_CmdToEnum(vr_applypostInit[i]);
      vr_applyCmd(keypostInit,vr_applypostInit[i],noIntrusiveOnly);
    }
    return;
  }

  if(key==defaultKey){
    for(SizeT i=0; i< vr_nbDefault;i++){
      Vr_applyKey keyDefault=vr_CmdToEnum(vr_applyDefault[i]);
      vr_applyCmd(keyDefault,vr_applyDefault[i],noIntrusiveOnly);
    }
    return;
  }

  vr_applyCmd(key,cmd,noIntrusiveOnly);

}




static VR_File* openOutputIOMatchFile(const HChar * fileName, const HChar * fileNameIOMatch, const HChar * strPost);
static VR_File* openOutputIOMatchFile(const HChar * fileName, const HChar * fileNameIOMatch, const HChar * strPost){
  /*Open output File*/
  HChar strFilename[VR_PATH_MAX];
  UInt sizeFilename;
  if( VR_(strncmp)(fileName, "",512)==0){
     if(vr.outputIOMatchRep==NULL){
        sizeFilename=VR_(snprintf)(strFilename, sizeof(strFilename), "%s%s",fileNameIOMatch,strPost);
     }else{
        sizeFilename=VR_(snprintf)(strFilename, sizeof(strFilename), "%s/%s%s",vr.outputIOMatchRep,"IOMatch",strPost);
     }
  }else{
     if(vr.outputIOMatchRep==NULL){
        sizeFilename=VR_(snprintf)(strFilename, sizeof(strFilename), "%s",fileName);
     }else{
        if(fileName[0]=='/'){
           VR_(umsg)("incompatible option --output-IOmatch-rep with abspath : %s\n", fileName);
           VR_(tool_panic)("incompatible option --output-IOmatch-rep with abspath");
        }
        sizeFilename=VR_(snprintf)(strFilename, sizeof(strFilename), "%s/%s", vr.outputIOMatchRep, fileName);
     }
  }
  if(sizeFilename >= sizeof(strFilename)){ //VR_(snprintf) truncates and returns the size written
     VR_(umsg)("IOMatch output filename too long (max %lu chars) : %s...\n", sizeof(strFilename)-1, strFilename);
     VR_(tool_panic)("vr_IOmatch_clr : output filename too long");
  }

  const HChar * strFilenameExpanded=   VR_(expand_file_name)(strPost,  strFilename);

  VR_(umsg)("Open IOMatchClr output file : `%s'... \n", strFilenameExpanded);
  VR_File* vr_IOmatchCLRFile = VR_(fopen)(strFilenameExpanded,
                                         VR_O_WRONLY | VR_O_CREAT | VR_O_TRUNC,
                                         VR_S_IRUSR|VR_S_IWUSR|VR_S_IRGRP|VR_S_IROTH);

  if(vr_IOmatchCLRFile==NULL){
      VR_(umsg)("ERROR (fopen) %s\n",strFilenameExpanded);
      VR_(tool_panic)("vr_IOmatch_clr : missing write file");
  }
  return vr_IOmatchCLRFile;
};


static HChar* stripSpace(HChar* str);
static HChar* stripSpace(HChar* str){
   if(str[0]==0) return str;

   HChar* res=str;
   while(res[0]==' ') res+=1;

   HChar* end=res;
   while(*end!=0) end+=1;

   end--;
   while(*end==' '){
      *end=0;
      end-=1;
   }
   return res;
}

static Bool vrIO_Parse_filterLineExec(void);
static Bool vrIO_Parse_filterLineExec(void){
   //Treat filter line exec key
   if( VR_(strncmp)(vr_IOmatch_CmdLine, vr_filterLineExecKeyStr, vr_filterLineExecKeyStrSize)==0 ){
      const HChar* filterExecCmd=stripSpace(vr_IOmatch_CmdLine+vr_filterLineExecKeyStrSize);
      if(IOMatch_verbose>3){
         VR_(umsg)("filter line exec str : %s\n", filterExecCmd);
      }

      if(vr_filter==True){
         VR_(tool_panic)("vr_IOmatch_clr : only one filter_line_exec cmd is accepted");
      }
      vr_filter=True;
      vr_IOMatch_strcpy(vr_filter_cmd,filterExecCmd,FILTER_SIZEMAX, "filter_line_exec command");
      Bool beginWord=True;
      Int indexWord=0;
      Int indexShift=0;
      Bool escaped=False;
      for(Int indexStr=0; indexStr<FILTER_SIZEMAX; indexStr++){

         HChar currentChar=vr_filter_cmd[indexStr];
         if(currentChar== '\\'){
            indexShift++;
            escaped=True;
            continue;
         }
         if(currentChar==0){
            vr_filter_cmd[indexStr-indexShift]=0;
            argvFiltered[indexWord+1]=NULL;
            break;
         }
         if(currentChar==' ' && (!escaped)){
            vr_filter_cmd[indexStr-indexShift]=0;
            indexWord++;
            if(indexWord==(ARGV_FILTER_MAX-1) ){
               VR_(tool_panic)("too many args for filter_line_exec:");
            }
            beginWord=True;
            escaped=False;
            continue;
         }
         if(beginWord && ((currentChar!=' ')|| escaped) ){
            argvFiltered[indexWord] = vr_filter_cmd+indexStr-indexShift;
            beginWord=False;
         }
         if(beginWord==False && ((currentChar!=' ')|| escaped)){
            vr_filter_cmd[indexStr-indexShift]=vr_filter_cmd[indexStr];
         }
         escaped=False;
      }

      if(IOMatch_verbose>1){
         VR_(umsg)("vr_filter_cmd: %s\n", argvFiltered[0]);
         Int indexArg=1;
         while(True){
            if(argvFiltered[indexArg]==NULL){
               break;
            }
            VR_(umsg)("\tARGV[%d]: %s\n", indexArg,argvFiltered[indexArg]);
            indexArg+=1;
         }
      }

       // Run the filterCMD
       if( VR_(pipe)(filter_fdin)!=0){
          VR_(umsg)("vr_IOmatchCLR: problem with PIPE fdin\n");
          VR_(tool_panic)("Pipe error");
       }
       if( VR_(pipe)(filter_fdout)!=0){
          VR_(umsg)("vr_IOmatchCLR: problem with PIPE fdout\n");
          VR_(tool_panic)("Pipe error");
       }
       filter_pid= VR_(fork)();
       if(filter_pid == 0){
          VR_(close)(filter_fdin[1]);
          if (VR_(dup2)(filter_fdin[0], STDIN_FILENO) < 0){
             VR_(umsg)("vr_IOmatchCLR: problem with DUP2 in pipe 0\n");
             VR_(exit)(1);
          }
          VR_(close)(filter_fdout[0]);
          if (VR_(dup2)(filter_fdout[1], STDOUT_FILENO) < 0){
             VR_(umsg)("vr_IOmatchCLR: problem with DUP2 out pipe 1\n");
             VR_(exit)(1);
          }

          VR_(execv)(argvFiltered[0], argvFiltered);

          /* If we are still alive here, execv failed. */
          VR_(umsg)("vr_IOmatchCLR: problem with EXECV\n");
          VR_(umsg)("ARGV[0] %s\n", argvFiltered[0]);
          Int indexArg=1;
          while(True){
             if(argvFiltered[indexArg]==NULL){
                break;
             }
             VR_(umsg)("ARGV[%d] %s\n", indexArg,argvFiltered[indexArg]);
             indexArg+=1;
          }
          VR_(tool_panic)("EXECV filter failed");
       }

       if (filter_pid < 0) {
          VR_(umsg)("vr_IOmatchCLR: problem with fork\n");
       }

       VR_(close)(filter_fdin[0]);
       VR_(close)(filter_fdout[1]);

       //initialize  vr_filtered_buff
       vr_filtered_buff=VR_(malloc)("vr_filtered_buff.1", LINE_SIZEMAX*sizeof(HChar));
       return True;
   }
   return False;
}

static Bool vrIO_Parse_default(void);
static Bool vrIO_Parse_default(void){
   //Treat default key
   if( VR_(strncmp)(vr_IOmatch_CmdLine, vr_defaultKeyStr, vr_defaultKeyStrSize)==0  ){
      const HChar* defaultAction=stripSpace(vr_IOmatch_CmdLine+vr_defaultKeyStrSize);
      if(IOMatch_verbose>2){
         VR_(umsg)("default action str : %s\n", defaultAction);
      }
      if (vr_valid_apply_cmd(defaultAction)){
         if(IOMatch_log_level>0){
             VR_(fprintf)(vr_IOmatchCLRFileLog, "default action [%lu] : %s\n",vr_nbDefault ,defaultAction);
         }
         if(vr_nbDefault>=DEFAULT_MAX){
            VR_(tool_panic)("vr_IOmatch_clr : too many default actions");
         }
         vr_IOMatch_strcpy(vr_applyDefault[vr_nbDefault],defaultAction, DEFAULT_SIZE_MAX, "default action");
         vr_nbDefault++;
      }else{
         VR_(umsg)("default action %s is not valid", defaultAction);
         VR_(tool_panic)("vr_IOmatch_clr : invalid action");
      }
      return True;
   }
   return False;
}

static Bool vrIO_Parse_emptyLine(void);
static Bool vrIO_Parse_emptyLine(void){
   //Treat ignoreEmptyLine key
   if( VR_(strncmp)(vr_IOmatch_CmdLine, vr_ignoreEmptyLineKeyStr, vr_ignoreEmptyLineKeyStrSize)==0  ){
      const HChar* boolStr=stripSpace(vr_IOmatch_CmdLine+vr_ignoreEmptyLineKeyStrSize);
      const HChar trueStr[]="true";
      const HChar falseStr[]="false";
      if( VR_(strncmp)(boolStr,trueStr, sizeof(trueStr))==0){
         ignoreEmptyLine=True;
         VR_(umsg)("ignoreEmptyLine=True\n");
      }else{
         if( VR_(strncmp)(boolStr,falseStr, sizeof(falseStr))==0){
            ignoreEmptyLine=False;
            VR_(umsg)("ignoreEmptyLine=False\n");
         }else{
            VR_(umsg)("ignore-empty-line %s is not valid", boolStr);
            VR_(tool_panic)("ignore-empty-line %s is not valid");
         }
      }

      if(IOMatch_verbose>2){
         VR_(umsg)("ignore-empty-line: %s\n", boolStr);
      }
      return True;
   }
   return False;
}

static Bool vrIO_Parse_init(void);
static Bool vrIO_Parse_init(void){
     //Treat init key
    if( VR_(strncmp)(vr_IOmatch_CmdLine, vr_initKeyStr, vr_initKeyStrSize)==0  ){
       const HChar* initAction=stripSpace(vr_IOmatch_CmdLine+vr_initKeyStrSize);
       if(IOMatch_verbose>2){
          VR_(umsg)("init action str : %s\n", initAction);
       }
       if (vr_valid_apply_cmd(initAction)){
         if( IOMatch_log_level>0){
            VR_(fprintf)(vr_IOmatchCLRFileLog, "init action [%lu] : %s\n",vr_nbInit , initAction);
         }
         if(vr_nbInit>=DEFAULT_MAX){
            VR_(tool_panic)("vr_IOmatch_clr : too many init actions");
         }
         vr_IOMatch_strcpy(vr_applyInit[vr_nbInit],initAction, DEFAULT_SIZE_MAX, "init action");
         vr_nbInit++;
       }else{
          VR_(umsg)("init action %s is not valid", initAction);
          VR_(tool_panic)("vr_IOmatch_clr : invalid action");
       }
       return True;
    }
    return False;
}

static Bool vrIO_Parse_postinit(void);
static Bool vrIO_Parse_postinit(void){
         //Treat postinit key
    if( VR_(strncmp)(vr_IOmatch_CmdLine, vr_postinitKeyStr, vr_postinitKeyStrSize)==0  ){
       const HChar* postinitAction=stripSpace(vr_IOmatch_CmdLine+vr_postinitKeyStrSize);
       if(IOMatch_verbose>2){
          VR_(umsg)("post-init action str : %s\n", postinitAction);
       }
       if (vr_valid_apply_cmd(postinitAction)){
         if( IOMatch_log_level>0){
            VR_(fprintf)(vr_IOmatchCLRFileLog, "postinit action [%lu] : %s\n",vr_nbpostInit , postinitAction);
         }
         if(vr_nbpostInit>=DEFAULT_MAX){
            VR_(tool_panic)("vr_IOmatch_clr : too many post-init actions");
         }
         vr_IOMatch_strcpy(vr_applypostInit[vr_nbpostInit], postinitAction, DEFAULT_SIZE_MAX, "post-init action");
         vr_nbpostInit++;
       }else{
          VR_(umsg)("post init action %s is not valid", postinitAction);
          VR_(tool_panic)("vr_IOmatch_clr : invalid action");
       }
       return True;
    }
    return False;
}

static Bool vrIO_Parse_bmatch(void);
static Bool vrIO_Parse_bmatch(void){
   //Treat bmatch key
   if( VR_(strncmp)(vr_IOmatch_CmdLine, vr_bmatchKeyStr, vr_bmatchKeyStrSize)==0 ){
      vr_allocate_match_if_needed();
      if(vr_nbMatch>= vr_nb_match_max){
         VR_(tool_panic)("vr_IOmatch_clr : to many match");
      }
      const HChar* matchPattern=vr_IOmatch_CmdLine+vr_bmatchKeyStrSize;
      if( IOMatch_log_level>0){
         VR_(fprintf)(vr_IOmatchCLRFileLog, "bmatch pattern [%lu] : %s\n",vr_nbMatch ,matchPattern);
      }
      vr_match_tab[vr_nbMatch].match_pattern=VR_(strdup)("bmatch.patterndup", matchPattern);
      vr_match_tab[vr_nbMatch].is_break_match_pattern=True;
      vr_match_tab[vr_nbMatch].is_exact_match_pattern=!(vr_containWildCard(matchPattern));
      vr_match_tab[vr_nbMatch].count_match=0;
      vr_match_tab[vr_nbMatch].nb_apply_match=0;
      vr_match_tab[vr_nbMatch].nb_post_apply_match=0;
      vr_nbMatch++;
      return True;
   }
   return False;
}

static Bool vrIO_Parse_cmatch(void);
static Bool vrIO_Parse_cmatch(void){
   if( VR_(strncmp)(vr_IOmatch_CmdLine, vr_cmatchKeyStr, vr_cmatchKeyStrSize)==0 ){
      vr_allocate_match_if_needed();
      if(vr_nbMatch>= vr_nb_match_max){
         VR_(tool_panic)("vr_IOmatch_clr : to many match");
      }
      const HChar* matchPattern=vr_IOmatch_CmdLine+vr_cmatchKeyStrSize;
      if( IOMatch_log_level>0){
         VR_(fprintf)(vr_IOmatchCLRFileLog, "cmatch pattern [%lu] : %s\n",vr_nbMatch ,matchPattern);
      }
      vr_match_tab[vr_nbMatch].match_pattern=VR_(strdup)("cmatch.patterndup", matchPattern);
      vr_match_tab[vr_nbMatch].is_break_match_pattern=False;
      vr_match_tab[vr_nbMatch].is_exact_match_pattern=!(vr_containWildCard(matchPattern));
      vr_match_tab[vr_nbMatch].count_match=0;
      vr_match_tab[vr_nbMatch].nb_apply_match=0;
      vr_match_tab[vr_nbMatch].nb_post_apply_match=0;
      vr_nbMatch++;
      return True;
   }
   return False;
}

static Bool vrIO_Parse_apply(void);
static Bool vrIO_Parse_apply(void){
    if( VR_(strncmp)(vr_IOmatch_CmdLine, vr_applyKeyStr, vr_applyKeyStrSize)==0 ){
      const HChar* applyCmd=stripSpace(vr_IOmatch_CmdLine+vr_applyKeyStrSize);
      if(IOMatch_verbose>2){
         VR_(umsg)("apply : %s\n", applyCmd);
      }
      if(vr_nbMatch<=0){
         VR_(tool_panic)("vr_IOmatch_clr : match expected before apply ");
      }
      if(!vr_valid_apply_cmd(applyCmd)){
         VR_(umsg)("apply action %s is not valid\n", applyCmd);
         VR_(tool_panic)("vr_IOmatch_clr : invalid action");
      }
      vr_match_data_t* last_match_data=&(vr_match_tab[vr_nbMatch-1]);
      if( (last_match_data->nb_apply_match) >= APPLY_PER_MATCH_MAX ){
         VR_(tool_panic)("vr_IOmatch_clr : too many apply per match ");
      }
      vr_IOMatch_strcpy( last_match_data->apply_match[last_match_data->nb_apply_match], applyCmd, MATCH_SIZE_MAX, "apply action");
      (last_match_data->nb_apply_match)++;
      return True;
    }
   return False;
}

static Bool vrIO_Parse_postapply(void);
static Bool vrIO_Parse_postapply(void){
   if( VR_(strncmp)(vr_IOmatch_CmdLine, vr_postApplyKeyStr, vr_postApplyKeyStrSize)==0 ){
      const HChar* applyCmd=stripSpace(vr_IOmatch_CmdLine+vr_postApplyKeyStrSize);
      if(IOMatch_verbose>2){
         VR_(umsg)("post_apply : %s\n", applyCmd);
      }
      if(vr_nbMatch<=0){
         VR_(tool_panic)("vr_IOmatch_clr : match expected before post-apply ");
      }
      if(!vr_valid_apply_cmd(applyCmd)){
         VR_(umsg)("post-apply action %s is not valid\n", applyCmd);
         VR_(tool_panic)("vr_IOmatch_clr : invalid action");
      }
      vr_match_data_t* last_match_data=&(vr_match_tab[vr_nbMatch-1]);
      if(!(last_match_data->is_break_match_pattern)){
         VR_(tool_panic)("cmatch and post_apply are incompatible ");
      }

      if((last_match_data->nb_post_apply_match)>=POST_APPLY_PER_MATCH_MAX ){
         VR_(tool_panic)("vr_IOmatch_clr : too many post-apply per match ");
      }
      vr_IOMatch_strcpy( last_match_data->post_apply_match[last_match_data->nb_post_apply_match], applyCmd, MATCH_SIZE_MAX, "post-apply action");
      (last_match_data->nb_post_apply_match)++;
      return True;
   }
   return False;
}

static Bool vrIO_Parse_verbose(void);
static Bool vrIO_Parse_verbose(void){
   if( VR_(strncmp)(vr_IOmatch_CmdLine, vr_verboseKeyStr, vr_verboseKeyStrSize)==0 ){
      const HChar* verboseStr=stripSpace(vr_IOmatch_CmdLine+vr_verboseKeyStrSize);
      IOMatch_verbose=VR_(strtoull10)(verboseStr,  NULL);
      return True;
   }
   return False;
}


static Bool vrIO_Parse_logLevel(void);
static Bool vrIO_Parse_logLevel(void){
   if( VR_(strncmp)(vr_IOmatch_CmdLine, vr_logLevelKeyStr, vr_logLevelKeyStrSize)==0 ){
      const HChar* logLevelStr=stripSpace(vr_IOmatch_CmdLine+vr_logLevelKeyStrSize);
      IOMatch_log_level=VR_(strtoull10)(logLevelStr,  NULL);
      return True;
   }
   return False;
}

static Bool vrIO_Parse_matchMax(void);
static Bool vrIO_Parse_matchMax(void){
   if( VR_(strncmp)(vr_IOmatch_CmdLine, vr_nbMatchMaxKeyStr, vr_nbMatchMaxKeyStrSize)==0 ){
      if(vr_nbMatch>0){
         VR_(tool_panic)("vr_IOmatch_clr : nb-match-max is invalid after bmatch of cmatch");
      }
      const HChar* nbMatchMaxStr=stripSpace(vr_IOmatch_CmdLine+vr_nbMatchMaxKeyStrSize);
      vr_nb_match_max=VR_(strtoull10)(nbMatchMaxStr,  NULL);
      return True;
   }
   return False;
}


static Bool vrIO_Parse_permutableBmatchIndexes(void);
static Bool vrIO_Parse_permutableBmatchIndexes(void){
   if( VR_(strncmp)(vr_IOmatch_CmdLine, vr_permutableBmatchIndexesKeyStr, vr_permutableBmatchIndexesKeyStrSize)==0 ){
      HChar* indexesStr=stripSpace(vr_IOmatch_CmdLine+vr_permutableBmatchIndexesKeyStrSize);
      HChar* next;
      vr_reorgBegin  =VR_(strtoull10)(indexesStr, &next );
      vr_reorgEnd =VR_(strtoull10)(next, NULL );

      if(vr_reorgEnd <=vr_reorgBegin){
         VR_(tool_panic)("vr_IOmatch_clr : vr_reorgEnd < vr_reorgBegin");
      }
      if(vr_reorgEnd >=vr_nb_match_max){
         VR_(tool_panic)("vr_IOmatch_clr : vr_reorgEnd >= vr_nb_match_max");
      }
      return True;
   }
   return False;
}

static Bool vrIO_Parse_dumpStdout(const HChar * fileName);
static Bool vrIO_Parse_dumpStdout(const HChar * fileName){
   if( VR_(strncmp)(vr_IOmatch_CmdLine, vr_dumpStdoutKeyStr, vr_dumpStdoutKeyStrSize)==0 ){
      const HChar* dumpStr=stripSpace(vr_IOmatch_CmdLine+vr_dumpStdoutKeyStrSize);
      vr_dumpStdout=True;
      vr_IOmatchCLRFileStdout=openOutputIOMatchFile(dumpStr,fileName,".stdout-%p");
      return True;
   }
   return False;
}

static Bool vrIO_Parse_dumpFilteredStdout(const HChar * fileName);
static Bool vrIO_Parse_dumpFilteredStdout(const HChar * fileName){
    if( VR_(strncmp)(vr_IOmatch_CmdLine, vr_dumpFilteredStdoutKeyStr, vr_dumpFilteredStdoutKeyStrSize)==0 ){
       const HChar* dumpStr=stripSpace(vr_IOmatch_CmdLine+vr_dumpFilteredStdoutKeyStrSize);
       vr_dumpFilteredStdout=True;
       vr_IOmatchCLRFileFilteredStdout=openOutputIOMatchFile(dumpStr,fileName,".filtered.stdout-%p");
      return True;
   }
   return False;
}


void vr_IOmatch_clr_init (const HChar * fileName) {
  /*Open input File*/
  VR_(umsg)("Open IOMatchClr file : `%s'... \n", fileName);
  vr.IOMatchCLRFileInput= VR_(fd_open)(fileName, VR_O_RDONLY,0);

  if (vr.IOMatchCLRFileInput == -1) {
    VR_(umsg)("ERROR (open)\n");
    VR_(exit)(1);
  }

  /*Open output File*/
  vr_IOmatchCLRFileLog=openOutputIOMatchFile("",fileName, ".log-%p");

  /*Allocate requiered Buffer*/
  vr_IOmatch_CmdLine = VR_(malloc)("vr_IOmatch_cl_init.1", LINE_SIZEMAX*sizeof(HChar));
  vr_writeLineBuff = VR_(malloc)("vr_IOmatch_cl_init.2", LINE_SIZEMAX*sizeof(HChar));
  vr_writeLineBuff[0]=0;
  vr_writeLineBuffCurrent= vr_writeLineBuff;

  /*Loop over input line until first expect key*/

  while (! get_fullnc_line(vr.IOMatchCLRFileInput, &vr_IOmatch_CmdLine)) {

     if(IOMatch_verbose>3){
        VR_(umsg)("debug line : %s\n", vr_IOmatch_CmdLine);
     }

     if( vrIO_Parse_default()){ continue ;}
     if( vrIO_Parse_emptyLine()){ continue ;}
     if( vrIO_Parse_init()){ continue ;}
     if( vrIO_Parse_postinit()){ continue ;}
     if( vrIO_Parse_bmatch()){ continue ;}
     if( vrIO_Parse_cmatch()){ continue ;}
     if( vrIO_Parse_apply()){ continue ;}
     if( vrIO_Parse_postapply()){ continue ;}
     if( vrIO_Parse_verbose()){ continue ;}
     if( vrIO_Parse_logLevel()){ continue ;}
     if( vrIO_Parse_matchMax()){ continue ;}
     if( vrIO_Parse_permutableBmatchIndexes()){ continue ;}
     if( vrIO_Parse_dumpStdout(fileName)){ continue ;}
     if( vrIO_Parse_dumpFilteredStdout(fileName)){ continue ;}
     if( vrIO_Parse_filterLineExec()){ continue ;}

     VR_(umsg)("Unused line : %s\n", vr_IOmatch_CmdLine);
     VR_(tool_panic)("vr_IOmatchCLR: bad IOMatch script\n");
  }//End while loop over line

  VR_(free)(vr_IOmatch_CmdLine);
  VR_(close)(vr.IOMatchCLRFileInput);

  // the permutable section (if declared: vr_reorgBegin < vr_reorgEnd) must
  // be made of match keys of the script
  if(vr_reorgBegin < vr_reorgEnd && vr_reorgEnd >= vr_nbMatch){
     VR_(umsg)("vr_IOmatchCLR: permutable-bmatch-indexes %lu %lu: only %lu bmatch/cmatch keys\n",
               vr_reorgBegin, vr_reorgEnd, vr_nbMatch);
     VR_(tool_panic)("vr_IOmatchCLR: vr_reorgEnd>=vr_nbMatch\n");
  }

  vr_IOmatch_apply_clr("init", True);
}



static int readlineCharByChar(int fd, char* msgRead,int sizeMax);
// return the size read including the end of line (always 0-terminated),
// -1 on read error or end of file, -2 if the line does not fit in sizeMax
static int readlineCharByChar(int fd, char* msgRead,int sizeMax){
  int totalSize=0;
  while(totalSize<sizeMax-1){
    char buffer[1];
    int size=VR_(read)(fd,buffer, 1);
    if(size==1){
      msgRead[totalSize]=buffer[0];
      if(buffer[0]=='\n' || buffer[0]==0){
         msgRead[totalSize]=0;
         return totalSize+1;
      }else{
         totalSize+=1;
      }
      continue;
    }else{
       msgRead[totalSize]=0;
       return -1;
    }
  }
  msgRead[totalSize]=0;
  return -2;
};

static inline Bool isApplyMatchBreakable(Bool* isMatchPtr,//inout,
                                         Int* previousMatchIndexPtr,//out
                                         SizeT matchIndex, const HChar* filteredBuf)//in
{
   if( vr_string_match(matchIndex, filteredBuf)){
      *isMatchPtr=True;
      vr_match_data_t* current_match=&(vr_match_tab[matchIndex]);
      //The line match the expect pattern
      if(IOMatch_verbose>0){
         VR_(umsg)("match [%lu]: |%s|\n",matchIndex ,vr_writeLineBuffCurrent);
      }
      (current_match->count_match)++;
      if(IOMatch_log_level>0){
         VR_(fprintf)(vr_IOmatchCLRFileLog,"match [%lu]: %s\n",matchIndex ,vr_writeLineBuffCurrent);
      }
      if(vr_filter){
         if(IOMatch_verbose>1){
            VR_(umsg)("match(filtered): |%s|\n", filteredBuf);
         }
         if(IOMatch_log_level>0){
            VR_(fprintf)(vr_IOmatchCLRFileLog,"match(filtered): %s\n", filteredBuf);
         }
      }
      //Loop apply to DO
      if(current_match->nb_apply_match==0){
         vr_IOmatch_apply_clr("default", False);
      }
      for(SizeT applyIndex=0 ; applyIndex< current_match->nb_apply_match; applyIndex++){
         vr_IOmatch_apply_clr((current_match->apply_match)[applyIndex], False);
      }
      if(current_match->nb_post_apply_match!=0){
         *previousMatchIndexPtr=matchIndex;
      }
      if(current_match->is_break_match_pattern){
         return True;
         //break; //match only once
      }
   }
   return False;
}

void vr_IOmatch_clr_checkmatch(const HChar* writeLine,SizeT size){
   /*As the syscall to not give always a full line we need to create a buffer and to treat the buffer only we detect the end of line*/
  static Bool first=True;

   SizeT totalSize= (vr_writeLineBuffCurrent - vr_writeLineBuff) + size;
   if(totalSize >=  LINE_SIZEMAX){
      VR_(tool_panic)("vr_IOmatchCLR: line sizemax excedeed\n");
   }
   //memcpy and not strncat : writeLine may contain 0 bytes (binary output)
   VR_(memcpy)(vr_writeLineBuffCurrent , writeLine, size);
   vr_writeLineBuff[totalSize]=0;

   if(IOMatch_verbose>4){
     VR_(umsg)("vr_writeLineBuff: |%s|\n",vr_writeLineBuff);
   }

   vr_writeLineBuffCurrent=vr_writeLineBuff;

   //Search end of file
   for( SizeT i =0; i<totalSize ; i++){
       if(vr_writeLineBuff[i]=='\n'){
          vr_writeLineBuff[i]=0;
          HChar* filteredBuf=vr_writeLineBuffCurrent;

          if(vr_dumpStdout){
             VR_(fprintf)(vr_IOmatchCLRFileStdout,"%s\n", vr_writeLineBuffCurrent);
          }
          if(vr_filter){
             // apply filter
             vr_writeLineBuff[i]='\n';
             VR_(write)(filter_fdin[1],vr_writeLineBuffCurrent, i+1 - (vr_writeLineBuffCurrent -vr_writeLineBuff ));
             vr_writeLineBuff[i]=0;

             Int sizeRead=readlineCharByChar(filter_fdout[0], vr_filtered_buff, LINE_SIZEMAX);

             if(sizeRead==-1){
                VR_(umsg)("vr_IOmatchCLR: filter read error (filter output closed before end of line ?)\n");
                VR_(tool_panic)("vr_IOmatch_clr : filter read error");
             }
             if(sizeRead==-2){
                VR_(umsg)("vr_IOmatchCLR: filter output line longer than %d chars\n", LINE_SIZEMAX-1);
                VR_(tool_panic)("vr_IOmatch_clr : filter output line too long");
             }
             filteredBuf=vr_filtered_buff;
             if(vr_dumpFilteredStdout){
                VR_(fprintf)(vr_IOmatchCLRFileFilteredStdout,"%s\n", vr_filtered_buff);
             }
          }

          if(first){
             if( !ignoreEmptyLine || (filteredBuf[0]!=0) ){
                if( IOMatch_log_level>0){
                   VR_(fprintf)(vr_IOmatchCLRFileLog,"post-init:\n");
                }
                vr_IOmatch_apply_clr("post-init", False);
                vr_countPostInit+=1;
                first=False;
             }
          }

          if(previousMatchIndex!=-1 ){
             if((ignoreEmptyLine) && (filteredBuf[0]==0 )){
                if(IOMatch_verbose >0){
                   VR_(umsg)("empty Line ignored: \n");
                }
             }else{
                if(IOMatch_verbose >0){
                   VR_(umsg)("post apply:\n");
                }
                vr_match_data_t* previous_match=&(vr_match_tab[previousMatchIndex]);
                for(SizeT postApplyIndex=0 ; postApplyIndex< previous_match->nb_post_apply_match; postApplyIndex++){
                   vr_IOmatch_apply_clr((previous_match->post_apply_match)[postApplyIndex], False);
                }
                previousMatchIndex=-1;
             }
          }

          if(previousMatchIndex==-1){
             Bool matchFound=False;
             Bool needToBreak=False;
             for(SizeT matchIndex=0; matchIndex< vr_nbMatch; matchIndex++){
                SizeT matchIndexReorg=matchIndex;
                if( (vr_reorgBegin <= matchIndex) &&  (matchIndex <= vr_reorgEnd)){
                   matchIndexReorg= vr_lastReorgMatch + (matchIndex-vr_reorgBegin);
                   if(matchIndexReorg> vr_reorgEnd){
                      matchIndexReorg = matchIndexReorg -vr_reorgEnd+vr_reorgBegin-1;
                   }
                }

                needToBreak=isApplyMatchBreakable(&matchFound, &previousMatchIndex,
                                                  matchIndexReorg,filteredBuf);
                if(matchFound){
                   vr_lastReorgMatch=matchIndexReorg;
                }
                if(needToBreak)  break;
             }


             if( matchFound==False){
                if(IOMatch_log_level>1){
                   VR_(fprintf)(vr_IOmatchCLRFileLog,"line unmatch          : |%s|\n", vr_writeLineBuffCurrent);
                   VR_(fprintf)(vr_IOmatchCLRFileLog,"line(filtered) unmatch: |%s|\n", filteredBuf);
                }
                if(IOMatch_verbose>1){
                   VR_(umsg)("line unmatch          : |%s|\n", vr_writeLineBuffCurrent);
                   VR_(umsg)("line(filtered) unmatch: |%s|\n", filteredBuf);
                }
             }
          }
          vr_writeLineBuffCurrent= vr_writeLineBuff+i+1;
       }
   }

   //Move the end of buffer at the begin
   SizeT nbRemain=vr_writeLineBuff+totalSize-vr_writeLineBuffCurrent;
   for(SizeT i=0 ; i< nbRemain; i++){
      vr_writeLineBuff[i]=vr_writeLineBuffCurrent[i];
   }
   vr_writeLineBuff[nbRemain]=0;
   vr_writeLineBuffCurrent=vr_writeLineBuff+nbRemain;

}


void vr_IOmatch_clr_finalize (void){
  if(vr_countPostInit==0 && vr_nbpostInit!=0){
     if( IOMatch_log_level>0 ){
        VR_(fprintf)(vr_IOmatchCLRFileLog,"post-init:\n");
     }
     vr_IOmatch_apply_clr("post-init", True);
  }


  // If post_apply need to be applied
  if(previousMatchIndex!=-1){
    vr_match_data_t* previous_match=&(vr_match_tab[previousMatchIndex]);
    for(SizeT postApplyIndex=0 ; postApplyIndex< previous_match->nb_post_apply_match; postApplyIndex++){
       vr_IOmatch_apply_clr((previous_match->post_apply_match)[postApplyIndex], True);
    }
    previousMatchIndex=-1;
  }

  if(IOMatch_log_level>0){
     VR_(fprintf)(vr_IOmatchCLRFileLog,"match pattern count\n");
  }
  if(IOMatch_verbose>0){
     VR_(umsg)("match pattern count\n");
  }
  for(SizeT matchIndex=0; matchIndex< vr_nbMatch; matchIndex++){
     SizeT count=vr_match_tab[matchIndex].count_match;
     if(IOMatch_log_level>0){
        VR_(fprintf)(vr_IOmatchCLRFileLog,"\t%lu : %s\n", count, vr_match_tab[matchIndex].match_pattern);
     }
     if(IOMatch_verbose>0){
        VR_(umsg)("\t%lu : %s\n", count, vr_match_tab[matchIndex].match_pattern);
     }
  }

   //free and close evrything
   VR_(free)(vr_writeLineBuff);
   if(vr_filter){
      vr_close_filter();
   }

   for(SizeT i=0; i< vr_nbMatch; i++){
     VR_(free)(vr_match_tab[i].match_pattern);
   }

   VR_(fclose)(vr_IOmatchCLRFileLog);
   if(vr_dumpStdout){
     VR_(fclose)(vr_IOmatchCLRFileStdout);
   }
   if(vr_IOmatchCLRFileFilteredStdout!=NULL){
     VR_(fclose)(vr_IOmatchCLRFileFilteredStdout);
   }
}
