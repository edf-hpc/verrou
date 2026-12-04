
/*--------------------------------------------------------------------*/
/*--- Verrou: a FPU instrumentation tool.                          ---*/
/*--- System services of the core: native implementation (libc).   ---*/
/*---                                             vr_sys_native.c  ---*/
/*--------------------------------------------------------------------*/

/*
   This file is part of Verrou, a FPU instrumentation tool.

   Copyright (C) 2026 EDF
     B. Lathuilière <bruno.lathuiliere@edf.fr>

   VR_(get_line) reproduces the behaviour of VG_(get_line)
   (coregrind/m_errormgr.c) of Valgrind:
   Copyright (C) 2000-2017 Julian Seward, jseward@acm.org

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

/* Compiled only with VR_SYS_NATIVE (native tests of the core); the
   Valgrind tool uses the services of Valgrind itself. */

#include "vr_sys.h"

#include <ctype.h>
#include <stdarg.h>

Int vr_sys_verbosity = 1; // default of Valgrind (-q: 0, -v: 2)

/*--- Printing --------------------------------------------------------*/

static UInt vr_sys_vmsg (const HChar* format, va_list args) {
   fflush(stdout);
   Int n = fprintf(stderr, "==%d== ", (Int)getpid());
   n += vfprintf(stderr, format, args);
   return n < 0 ? 0 : (UInt)n;
}

UInt vr_sys_umsg (const HChar* format, ...) {
   va_list args;
   va_start(args, format);
   UInt n = vr_sys_vmsg(format, args);
   va_end(args);
   return n;
}

UInt vr_sys_message (VR_MsgKind kind, const HChar* format, ...) {
   (void)kind;
   va_list args;
   va_start(args, format);
   UInt n = vr_sys_vmsg(format, args);
   va_end(args);
   return n;
}

void vr_sys_message_flush (void) {
   fflush(stderr);
}

/*--- Errors and termination ------------------------------------------*/

void vr_sys_tool_panic (const HChar* str) {
   vr_output_flush_all();
   fprintf(stderr, "\nverrou: the 'impossible' happened:\n   %s\n", str);
   abort();
}

void vr_sys_assert_fail (Bool isCore, const HChar* expr, const HChar* file,
                         Int line, const HChar* fn, const HChar* format, ...) {
   (void)isCore;
   fprintf(stderr, "\nverrou: %s:%d (%s): Assertion '%s' failed.\n",
           file, line, fn, expr);
   if (format != NULL && format[0] != 0) {
      va_list args;
      va_start(args, format);
      vfprintf(stderr, format, args);
      va_end(args);
   }
   abort();
}

void vr_sys_user_error (const HChar* format, ...) {
   HChar msg[1024];
   va_list args;
   va_start(args, format);
   vsnprintf(msg, sizeof msg, format, args);
   va_end(args);
   SizeT len = strlen(msg);
   vr_sys_umsg("Error: %s%s", msg, (len > 0 && msg[len-1] == '\n') ? "" : "\n");
   fflush(stderr);
   vr_sys_exit(1);
}

void vr_sys_exit (Int status) {
   vr_output_flush_all();
   exit(status);
}

/*--- Memory: as Valgrind, no NULL returned ---------------------------*/

void* vr_sys_malloc (const HChar* cc, SizeT nbytes) {
   void* p = malloc(nbytes == 0 ? 1 : nbytes);
   if (p == NULL) {
      fprintf(stderr, "verrou: out of memory (%s, %lu bytes)\n", cc, nbytes);
      abort();
   }
   return p;
}

void* vr_sys_calloc (const HChar* cc, SizeT n, SizeT bytes_per_elem) {
   void* p = calloc(n == 0 ? 1 : n, bytes_per_elem == 0 ? 1 : bytes_per_elem);
   if (p == NULL) {
      fprintf(stderr, "verrou: out of memory (%s, %lu x %lu bytes)\n", cc, n, bytes_per_elem);
      abort();
   }
   return p;
}

HChar* vr_sys_strdup (const HChar* cc, const HChar* s) {
   if (s == NULL)
      return NULL;
   SizeT len = strlen(s) + 1;
   HChar* d = vr_sys_malloc(cc, len);
   memcpy(d, s, len);
   return d;
}

/*--- Strings ---------------------------------------------------------*/

// Decimal only, leading spaces and sign allowed, no overflow detection:
// endptr is str when nothing is converted
Long vr_sys_strtoll10 (const HChar* str, HChar** endptr) {
   const HChar* str0 = str;
   Bool neg = False, converted = False;
   Long n = 0;
   while (isspace((UChar)*str)) str++;
   if (*str == '-') { str++; neg = True; }
   else if (*str == '+') { str++; }
   while (*str >= '0' && *str <= '9') {
      converted = True;
      n = 10 * n + (*str - '0');
      str++;
   }
   if (!converted) str = str0;
   if (neg) n = -n;
   if (endptr) *endptr = (HChar*)str;
   return n;
}

ULong vr_sys_strtoull10 (const HChar* str, HChar** endptr) {
   const HChar* str0 = str;
   Bool converted = False;
   ULong n = 0;
   while (isspace((UChar)*str)) str++;
   if (*str == '+') { str++; }
   while (*str >= '0' && *str <= '9') {
      converted = True;
      n = 10 * n + (ULong)(*str - '0');
      str++;
   }
   if (!converted) str = str0;
   if (endptr) *endptr = (HChar*)str;
   return n;
}

// The whole string matches the pattern: * any sequence (even empty), ?
// any character, no escape
Bool vr_sys_string_match (const HChar* pat, const HChar* str) {
   const HChar* starPat = NULL; // after the last * seen
   const HChar* starStr = NULL; // position in str matched by this *
   while (*str != 0) {
      if (*pat == '*') {
         starPat = ++pat;
         starStr = str;
      } else if (*pat == '?' || (*pat != 0 && *pat == *str)) {
         pat++;
         str++;
      } else if (starPat != NULL) {
         pat = starPat;
         str = ++starStr;
      } else {
         return False;
      }
   }
   while (*pat == '*') pat++;
   return *pat == 0;
}

/*--- Files -----------------------------------------------------------*/

Bool vr_sys_is_dir (const HChar* name) {
   struct stat buf;
   return stat(name, &buf) == 0 && S_ISDIR(buf.st_mode);
}

// Same buffering as Valgrind: one buffer shared by all the descriptors
// (a file must be read to the end before another one)
static Int vr_sys_get_char (Int fd, HChar* out_buf) {
   static HChar buf[256];
   static Int buf_size = 0;
   static Int buf_used = 0;
   if (buf_used == buf_size) {
      ssize_t r = read(fd, buf, sizeof buf);
      if (r < 0) return (Int)r;
      buf_size = (Int)r;
      buf_used = 0;
   }
   if (buf_size == 0)
      return 0;
   *out_buf = buf[buf_used];
   buf_used++;
   return 1;
}

// Non-blank non-comment line, trailing spaces removed ; True at the end
// of the file. The last line, when it has no \n, is returned as read
// (neither trimmed nor checked for a comment).
static Bool vr_sys_get_nbnc_line (Int fd, HChar** bufpp, SizeT* nBufp, Int* lineno) {
   HChar* buf  = *bufpp;
   SizeT nBuf = *nBufp;
   HChar ch;
   Int n;
   SizeT i;

   while (True) {
      buf[0] = 0;
      while (True) {
         n = vr_sys_get_char(fd, &ch);
         if (n == 1 && !isspace((UChar)ch)) break;
         if (n == 1 && ch == '\n')
            (*lineno)++;
         if (n <= 0) return True;
      }

      i = 0;
      buf[i++] = ch; buf[i] = 0;
      while (True) {
         n = vr_sys_get_char(fd, &ch);
         if (n <= 0) return False;
         if (ch == '\n') {
            (*lineno)++;
            break;
         }
         if (i > 0 && i == nBuf - 1) {
            *nBufp = nBuf = nBuf * 2;
            if (nBuf >= 100000)
               vr_sys_tool_panic("VR_(get_line): line longer than 100000 chars");
            HChar* newBuf = realloc(buf, nBuf);
            if (newBuf == NULL)
               vr_sys_tool_panic("VR_(get_line): out of memory");
            *bufpp = buf = newBuf;
         }
         buf[i++] = ch; buf[i] = 0;
      }
      while (i > 1 && isspace((UChar)buf[i-1])) {
         i--; buf[i] = 0;
      }
      if (buf[0] != '#') return False;
   }
}

// As VG_(get_line): also True on a location line of a suppression
// (fun:..., obj:..., ...)
Bool vr_sys_get_line (Int fd, HChar** bufpp, SizeT* nBufp, Int* lineno) {
   if (vr_sys_get_nbnc_line(fd, bufpp, nBufp, lineno))
      return True;
   const HChar* buf = *bufpp;
   return strncmp(buf, "fun:", 4) == 0
      || strncmp(buf, "obj:", 4) == 0
      || strcmp(buf, "...") == 0;
}

VR_File* vr_sys_fopen (const HChar* name, Int flags, Int mode) {
   Int fd = open(name, flags, mode);
   if (fd < 0)
      return NULL;
   const HChar* fmode = (flags & O_ACCMODE) == O_RDONLY ? "r"
                      : (flags & O_ACCMODE) == O_WRONLY ? ((flags & O_APPEND) ? "a" : "w")
                      : ((flags & O_APPEND) ? "a+" : "r+");
   VR_File* fp = fdopen(fd, fmode);
   if (fp == NULL)
      close(fd);
   return fp;
}

// getcwd at the first call (the start of the native tests)
const HChar* vr_sys_get_startup_wd (void) {
   static HChar* startup_wd = NULL;
   if (startup_wd == NULL)
      startup_wd = getcwd(NULL, 0);
   return startup_wd;
}
