
/*--------------------------------------------------------------------*/
/*--- Verrou: a FPU instrumentation tool.                          ---*/
/*--- System services of the core: native implementation (libc).   ---*/
/*---                                             vr_sys_native.h  ---*/
/*--------------------------------------------------------------------*/

/*
   This file is part of Verrou, a FPU instrumentation tool.

   Copyright (C) 2014-2026 EDF
     F. Févotte     <francois.fevotte@edf.fr>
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

/* Implementation of vr_sys.h with the libc, selected by VR_SYS_NATIVE:
   native tests of the core (with the sanitizers, impossible inside
   Valgrind). Included by vr_sys.h only. The services keep the semantics
   of their Valgrind counterpart (see vr_sys_native.c). */

#ifndef __VR_SYS_NATIVE_H
#define __VR_SYS_NATIVE_H

#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

/*--- Basic types (those of pub_tool_basics.h) ------------------------*/
typedef char               HChar;
typedef unsigned char      UChar;
typedef signed int         Int;
typedef unsigned int       UInt;
typedef signed long long   Long;
typedef unsigned long long ULong;
typedef unsigned long      UWord;
typedef signed long        Word;
typedef unsigned long      HWord;
typedef unsigned long      Addr;
typedef unsigned long      SizeT;
typedef unsigned char      Bool;
#define True  ((Bool)1)
#define False ((Bool)0)

#define LIKELY(x)   __builtin_expect(!!(x), 1)
#define UNLIKELY(x) __builtin_expect(!!(x), 0)

#define VR_SYS_PRINTF(f, a) __attribute__((format(printf, f, a)))

/*--- Printing --------------------------------------------------------*/
typedef enum { VR_UserMsg = 1, VR_DebugMsg } VR_MsgKind;
UInt vr_sys_umsg (const HChar* format, ...) VR_SYS_PRINTF(1, 2);
UInt vr_sys_message (VR_MsgKind kind, const HChar* format, ...) VR_SYS_PRINTF(2, 3);
void vr_sys_message_flush (void);
#define vr_sys_printf         printf
#define vr_sys_sprintf        sprintf
#define vr_sys_snprintf       snprintf

extern Int vr_sys_verbosity;

/*--- Errors and termination ------------------------------------------*/
__attribute__((noreturn)) void vr_sys_tool_panic (const HChar* str);
__attribute__((noreturn)) void vr_sys_assert_fail (Bool isCore, const HChar* expr,
                                                   const HChar* file, Int line,
                                                   const HChar* fn,
                                                   const HChar* format, ...);
#define vr_sys_exit           exit
__attribute__((noreturn)) void vr_sys_user_error (const HChar* format, ...) VR_SYS_PRINTF(1, 2);

/*--- Memory ----------------------------------------------------------*/
void*  vr_sys_malloc (const HChar* cc, SizeT nbytes);
void*  vr_sys_calloc (const HChar* cc, SizeT n, SizeT bytes_per_elem);
HChar* vr_sys_strdup (const HChar* cc, const HChar* s);
#define vr_sys_free           free
#define vr_sys_memcpy         memcpy
#define vr_sys_memset         memset

/*--- Strings ---------------------------------------------------------*/
#define vr_sys_strlen         strlen
#define vr_sys_strcmp         strcmp
#define vr_sys_strncmp        strncmp
#define vr_sys_strcpy         strcpy
#define vr_sys_strncpy        strncpy
#define vr_sys_strchr         strchr
#define vr_sys_strtok_r       strtok_r
#define vr_sys_strtod         strtod
Long  vr_sys_strtoll10 (const HChar* str, HChar** endptr);
ULong vr_sys_strtoull10 (const HChar* str, HChar** endptr);
Bool  vr_sys_string_match (const HChar* pat, const HChar* str);

/*--- Files -----------------------------------------------------------*/
#define vr_sys_fd_open        open
#define vr_sys_read           read
#define vr_sys_write          write
#define vr_sys_close          close
Bool vr_sys_get_line (Int fd, HChar** bufpp, SizeT* nBufp, Int* lineno);

typedef FILE VR_File;
VR_File* vr_sys_fopen (const HChar* name, Int flags, Int mode);
#define vr_sys_fprintf        fprintf
#define vr_sys_fclose         fclose

HChar* vr_sys_expand_file_name (const HChar* option_name, const HChar* format);

#define VR_O_RDONLY  O_RDONLY
#define VR_O_WRONLY  O_WRONLY
#define VR_O_CREAT   O_CREAT
#define VR_O_TRUNC   O_TRUNC
#define VR_O_EXCL    O_EXCL
#define VR_S_IRUSR   S_IRUSR
#define VR_S_IWUSR   S_IWUSR
#define VR_S_IRGRP   S_IRGRP
#define VR_S_IWGRP   S_IWGRP
#define VR_S_IROTH   S_IROTH
#define VR_PATH_MAX  PATH_MAX

/*--- Processes -------------------------------------------------------*/
#define vr_sys_getenv         getenv
#define vr_sys_getpid         getpid
#define vr_sys_system         system
#define vr_sys_fork           fork
#define vr_sys_waitpid        waitpid
#define vr_sys_pipe           pipe
#define vr_sys_dup2           dup2
static inline void vr_sys_execv (const HChar* filename, const HChar** argv) {
   execv(filename, (char* const*)argv);
}

#endif /* __VR_SYS_NATIVE_H */
