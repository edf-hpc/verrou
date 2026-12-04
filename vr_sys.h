
/*--------------------------------------------------------------------*/
/*--- Verrou: a FPU instrumentation tool.                          ---*/
/*--- System services of the core of verrou.                       ---*/
/*---                                                    vr_sys.h  ---*/
/*--------------------------------------------------------------------*/

/*
   This file is part of Verrou, a FPU instrumentation tool.

   Copyright (C) 2026 EDF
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

/* System services (printing, memory, strings, files, processes) used by
   the parts of verrou which do not depend on the instrumentation engine
   (exclusions, IOMatch, client requests, errors, traces, options).

   They are called through VR_(name) instead of VG_(name). The
   implementation is selected at compile time, without function pointer:
   - by default (tool Valgrind), VR_(name) is VG_(name) itself: no cost,
     same behaviour ;
   - with VR_SYS_NATIVE, the libc (vr_sys_native.h, vr_sys_native.c):
     native tests of the core, with the sanitizers ;
   - other implementations (DynamoRIO frontend) will define the same names
     (vr_sys_<name>).

   The services of the instrumentation engine itself (stack traces, debug
   information, error manager, translations, threads, gdbserver) are not
   system services: they stay out of this file (frontend interface).

   Only the services listed here may be used through VR_(): an unknown
   name does not compile. Their semantics are those of Valgrind, even when
   they differ from the libc (VR_(get_line), VR_(dup2), VR_(fd_open)...).
*/

#ifndef __VR_SYS_H
#define __VR_SYS_H

#define VR_(name) vr_sys_##name

// Before an exit of the tool (VR_(exit), VR_(user_error), VR_(tool_panic)):
// writes the buffers of the output files of this process (vr_output.c)
void vr_output_flush_all (void);

#if defined(VR_SYS_NATIVE)
#include "vr_sys_native.h"
#else

#include "pub_tool_basics.h"
#include "pub_tool_vki.h"
#include "pub_tool_libcbase.h"
#include "pub_tool_libcassert.h"
#include "pub_tool_libcfile.h"
#include "pub_tool_libcprint.h"
#include "pub_tool_libcproc.h"
#include "pub_tool_mallocfree.h"
#include "pub_tool_options.h"
#include "pub_tool_errormgr.h"   // VG_(get_line)
#include "pub_tool_seqmatch.h"   // VG_(string_match)

/*--- Printing --------------------------------------------------------*/
// Message to the user (prefixed by ==pid==), shown even with -q
#define vr_sys_umsg           VG_(umsg)
// Message of the given kind (VR_DebugMsg...), prefixed by ==pid==
#define vr_sys_message        VG_(message)
#define vr_sys_message_flush  VG_(message_flush)
#define VR_UserMsg            Vg_UserMsg
#define VR_DebugMsg           Vg_DebugMsg
// Raw output on the log of the tool (no prefix)
#define vr_sys_printf         VG_(printf)
#define vr_sys_sprintf        VG_(sprintf)
#define vr_sys_snprintf       VG_(snprintf)
// Returns size if the output is truncated (the libc: the full length)
#define vr_sys_vsnprintf      VG_(vsnprintf)

// Verbosity level of the tool (-v, -q): an lvalue
#define vr_sys_verbosity      VG_(clo_verbosity)

/*--- Errors and termination ------------------------------------------*/
// Internal error of verrou (a bug): report with stack traces, then exit
__attribute__((noreturn))
static inline void vr_sys_tool_panic(const HChar* str) {
   vr_output_flush_all();
   VG_(tool_panic)(str);
}
#define vr_sys_assert_fail    VG_(assert_fail)
__attribute__((noreturn))
static inline void vr_sys_exit(Int status) {
   vr_output_flush_all();
   VG_(exit)(status);
}

// Error of the user or of the environment (option, script, rule file,
// output directory...): "Error: " and the message (a final \n is added if
// missing), then exit with code 1, without the report of an internal error
__attribute__((noreturn)) PRINTF_CHECK(1, 2)
static inline void vr_sys_user_error(const HChar* format, ...) {
   HChar msg[1024];
   va_list vargs;
   va_start(vargs, format);
   VG_(vsnprintf)(msg, sizeof(msg), format, vargs);
   va_end(vargs);
   SizeT len = VG_(strlen)(msg);
   VG_(umsg)("Error: %s%s", msg, (len > 0 && msg[len-1] == '\n') ? "" : "\n");
   VG_(message_flush)();
   vr_sys_exit(1);
}

/*--- Memory (cc: cost centre, a name for the allocation statistics) ---*/
#define vr_sys_malloc         VG_(malloc)
#define vr_sys_calloc         VG_(calloc)
#define vr_sys_free           VG_(free)
#define vr_sys_strdup         VG_(strdup)
#define vr_sys_memcpy         VG_(memcpy)
#define vr_sys_memset         VG_(memset)

/*--- Strings ---------------------------------------------------------*/
#define vr_sys_strlen         VG_(strlen)
#define vr_sys_strcmp         VG_(strcmp)
#define vr_sys_strncmp        VG_(strncmp)
#define vr_sys_strcpy         VG_(strcpy)
#define vr_sys_strncpy        VG_(strncpy)
#define vr_sys_strchr         VG_(strchr)
#define vr_sys_strtok_r       VG_(strtok_r)
#define vr_sys_strtod         VG_(strtod)
#define vr_sys_strtoll10      VG_(strtoll10)
#define vr_sys_strtoull10     VG_(strtoull10)
// Shell-like pattern matching (* and ?)
#define vr_sys_string_match   VG_(string_match)

/*--- Files -----------------------------------------------------------*/
// File descriptors: VR_(fd_open) returns -1 on error
#define vr_sys_fd_open        VG_(fd_open)
#define vr_sys_read           VG_(read)
#define vr_sys_write          VG_(write)
#define vr_sys_close          VG_(close)
// Next non-blank line, without the comments (#): returns True at the end
// of the file (semantics of the suppression files of Valgrind)
#define vr_sys_get_line       VG_(get_line)
// True if the name is an existing directory
static inline Bool vr_sys_is_dir (const HChar* name) {
   struct vg_stat buf;
   SysRes res = VG_(stat)(name, &buf);
   return !sr_isError(res) && VKI_S_ISDIR(buf.mode);
}

// Buffered output files
typedef VgFile VR_File;
#define vr_sys_fopen          VG_(fopen)
#define vr_sys_fprintf        VG_(fprintf)
#define vr_sys_fclose         VG_(fclose)

// Working directory at the start of the process (NULL if it does not
// exist anymore): base of the relative file names (vr_expand.h)
#define vr_sys_get_startup_wd VG_(get_startup_wd)

#define VR_O_RDONLY  VKI_O_RDONLY
#define VR_O_WRONLY  VKI_O_WRONLY
#define VR_O_CREAT   VKI_O_CREAT
#define VR_O_TRUNC   VKI_O_TRUNC
#define VR_O_EXCL    VKI_O_EXCL
#define VR_S_IRUSR   VKI_S_IRUSR
#define VR_S_IWUSR   VKI_S_IWUSR
#define VR_S_IRGRP   VKI_S_IRGRP
#define VR_S_IWGRP   VKI_S_IWGRP
#define VR_S_IROTH   VKI_S_IROTH
#define VR_PATH_MAX  VKI_PATH_MAX

/*--- Processes -------------------------------------------------------*/
#define vr_sys_getenv         VG_(getenv)
#define vr_sys_getpid         VG_(getpid)
#define vr_sys_system         VG_(system)
#define vr_sys_fork           VG_(fork)
#define vr_sys_execv          VG_(execv)
#define vr_sys_waitpid        VG_(waitpid)
#define vr_sys_pipe           VG_(pipe)

// Returns the new descriptor, or -1 on error (as the libc)
static inline Int vr_sys_dup2(Int oldfd, Int newfd) {
   SysRes res = VG_(dup2)(oldfd, newfd);
   return sr_isError(res) ? -1 : (Int)sr_Res(res);
}

#endif /* VR_SYS_NATIVE */

/*--- Allocations with the place of the call as cost centre --------------
   VR_MALLOC(n), VR_CALLOC(n, size), VR_STRDUP(s): VR_(malloc)(cc, n)...
   with cc = "file:line" (--profile-heap=yes, messages of Valgrind when the
   memory is exhausted). */
#define VR_STRINGIFY_(x) #x
#define VR_STRINGIFY(x) VR_STRINGIFY_(x)
#define VR_CC __FILE__ ":" VR_STRINGIFY(__LINE__)
#define VR_MALLOC(n)    VR_(malloc)(VR_CC, (n))
#define VR_CALLOC(n, s) VR_(calloc)(VR_CC, (n), (s))
#define VR_STRDUP(s)    VR_(strdup)(VR_CC, (s))

#endif /* __VR_SYS_H */
