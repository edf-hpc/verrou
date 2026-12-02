
/*--------------------------------------------------------------------*/
/*--- Verrou: a FPU instrumentation tool.                          ---*/
/*--- System services of the core: native implementation (libc).   ---*/
/*---                                             vr_sys_native.c  ---*/
/*--------------------------------------------------------------------*/

/*
   This file is part of Verrou, a FPU instrumentation tool.

   Copyright (C) 2014-2026 EDF
     F. Févotte     <francois.fevotte@edf.fr>
     B. Lathuilière <bruno.lathuiliere@edf.fr>

   VR_(get_line) and VR_(expand_file_name) reproduce the behaviour of
   VG_(get_line) (coregrind/m_errormgr.c) and VG_(expand_file_name)
   (coregrind/m_options.c) of Valgrind:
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
   exit(1);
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

static void vr_sys_bad_file_name (const HChar* option_name, const HChar* format,
                                  const HChar* message) {
   fprintf(stderr, "verrou: Bad option: %s=%s\nverrou: %s", option_name, format, message);
   exit(1);
}

// %% -> %, %p -> pid, %n -> sequence number in the process, %q{VAR} ->
// value of VAR (error if unset) ; relative names are prefixed by the
// working directory (Valgrind: the one at startup)
HChar* vr_sys_expand_file_name (const HChar* option_name, const HChar* format) {
   static Int last_pid = 0;
   static Int seq_nr = 0;
   if (format[0] == 0)
      vr_sys_bad_file_name(option_name, format, "No filename given\n");
   if (format[0] == '~')
      vr_sys_bad_file_name(option_name, format,
                           "Filename begins with '~'\n"
                           "You probably expected the shell to expand the '~', but it\n"
                           "didn't.  The rules for '~'-expansion vary from shell to shell.\n"
                           "You might have more luck using $HOME instead.\n");

   SizeT len = strlen(format) + 1;
   SizeT j = 0;
   HChar* out = vr_sys_malloc("vr.sys.efn.1", len);
#define VR_ENSURE_SPACE(x)                                    \
   if (j + (x) >= len) {                                      \
      len += 10 + (x);                                        \
      HChar* newOut = realloc(out, len);                      \
      if (newOut == NULL) vr_sys_tool_panic("out of memory"); \
      out = newOut;                                           \
   }

   const HChar* f = format;
   while (*f) {
      if (*f != '%') {
         VR_ENSURE_SPACE(1);
         out[j++] = *f++;
         continue;
      }
      f++;
      if (*f == '%') {
         VR_ENSURE_SPACE(1);
         out[j++] = *f++;
      } else if (*f == 'p') {
         VR_ENSURE_SPACE(10);
         j += (SizeT)sprintf(&out[j], "%d", (Int)getpid());
         f++;
      } else if (*f == 'n') {
         Int pid = (Int)getpid();
         if (last_pid != pid)
            seq_nr = 0;
         last_pid = pid;
         seq_nr++;
         VR_ENSURE_SPACE(10);
         j += (SizeT)sprintf(&out[j], "%d", seq_nr);
         f++;
      } else if (*f == 'q') {
         f++;
         if (*f != '{')
            vr_sys_bad_file_name(option_name, format, "Expected '{' after '%q'\n");
         const HChar* name = ++f;
         while (*f != '}') {
            if (*f == 0)
               vr_sys_bad_file_name(option_name, format, "Missing '}' in %q specifier\n");
            f++;
         }
         SizeT nameLen = (SizeT)(f - name);
         HChar varName[nameLen + 1];
         memcpy(varName, name, nameLen);
         varName[nameLen] = 0;
         const HChar* value = getenv(varName);
         if (value == NULL) {
            fprintf(stderr, "verrou: Bad option: %s=%s\nverrou: Environment variable '%s' is not set\n",
                    option_name, format, varName);
            exit(1);
         }
         f++;
         SizeT valueLen = strlen(value);
         VR_ENSURE_SPACE(valueLen);
         memcpy(&out[j], value, valueLen);
         j += valueLen;
      } else {
         vr_sys_bad_file_name(option_name, format, "Expected 'p' or 'q' or '%' after '%'\n");
      }
   }
   VR_ENSURE_SPACE(1);
   out[j] = 0;
#undef VR_ENSURE_SPACE

   if (out[0] != '/') {
      HChar* cwd = getcwd(NULL, 0);
      if (cwd == NULL)
         vr_sys_bad_file_name(option_name, format,
                              "Current working dir doesn't exist, use absolute path\n");
      HChar* absout = vr_sys_malloc("vr.sys.efn.2", strlen(cwd) + 1 + strlen(out) + 1);
      sprintf(absout, "%s/%s", cwd, out);
      free(cwd);
      free(out);
      out = absout;
   }
   return out;
}
