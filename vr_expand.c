
/*--------------------------------------------------------------------*/
/*--- Verrou: a FPU instrumentation tool.                          ---*/
/*--- Expansion of the file names (see vr_expand.h).               ---*/
/*---                                                 vr_expand.c  ---*/
/*--------------------------------------------------------------------*/

/*
   This file is part of Verrou, a FPU instrumentation tool.

   Copyright (C) 2026 EDF
     B. Lathuilière <bruno.lathuiliere@edf.fr>

   The syntax and the behaviour are those of VG_(expand_file_name)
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

#include "vr_expand.h"

// %n: sequence number, restarted in a new process (fork)
static Int vr_expand_last_pid = 0;
static Int vr_expand_seq_nr = 0;

__attribute__((noreturn))
static void vr_expand_error (const HChar* option_name, const HChar* format, const HChar* message) {
   VR_(user_error)("%s=%s: %s\n", option_name, format, message);
}

static SizeT vr_expand_append (HChar* out, SizeT j, const HChar* s, SizeT len) {
   if (out != NULL)
      VR_(memcpy)(out + j, s, len);
   return j + len;
}

// Writes the expansion of format in out (if not NULL), returns its length
// (without the final 0). *seq: number of the next %n (incremented).
static SizeT vr_expand (const HChar* option_name, const HChar* format, HChar* out, Int* seq) {
   HChar num[32];
   SizeT j = 0;
   const HChar* f = format;
   while (*f != 0) {
      if (*f != '%') {
         j = vr_expand_append(out, j, f, 1);
         f++;
         continue;
      }
      f++;
      if (*f == '%') {
         j = vr_expand_append(out, j, "%", 1);
         f++;
      } else if (*f == 'p' || *f == 'n') {
         Int value = (*f == 'p') ? VR_(getpid)() : (*seq)++;
         Int len = VR_(snprintf)(num, sizeof(num), "%d", value);
         j = vr_expand_append(out, j, num, (SizeT)len);
         f++;
      } else if (*f == 'q') {
         f++;
         if (*f != '{')
            vr_expand_error(option_name, format, "expected '{' after '%q'");
         const HChar* name = ++f;
         while (*f != '}') {
            if (*f == 0)
               vr_expand_error(option_name, format, "missing '}' in %q specifier");
            f++;
         }
         SizeT nameLen = (SizeT)(f - name);
         HChar varName[nameLen + 1];
         VR_(memcpy)(varName, name, nameLen);
         varName[nameLen] = 0;
         const HChar* value = VR_(getenv)(varName);
         if (value == NULL) {
            HChar message[nameLen + 64];
            VR_(snprintf)(message, sizeof(message), "environment variable '%s' is not set", varName);
            vr_expand_error(option_name, format, message);
         }
         j = vr_expand_append(out, j, value, VR_(strlen)(value));
         f++;
      } else {
         vr_expand_error(option_name, format, "expected 'p', 'n', 'q' or '%' after '%'");
      }
   }
   return j;
}

HChar* vr_expand_file_name (const HChar* option_name, const HChar* format) {
   if (format[0] == 0)
      vr_expand_error(option_name, format, "no file name given");
   if (format[0] == '~')
      vr_expand_error(option_name, format,
                      "file name beginning with '~' (not expanded by the shell: use $HOME)");

   Int pid = VR_(getpid)();
   if (vr_expand_last_pid != pid) {
      vr_expand_last_pid = pid;
      vr_expand_seq_nr = 0;
   }
   Int seq = vr_expand_seq_nr + 1;

   // first pass: check of the name and length ; second pass: expansion
   Int seqCheck = seq;
   SizeT len = vr_expand(option_name, format, NULL, &seqCheck);
   HChar* out = VR_MALLOC(len + 1);
   vr_expand(option_name, format, out, &seq);
   out[len] = 0;
   vr_expand_seq_nr = seq - 1;

   // the expansion may begin with / even if format does not (%q{VAR})
   if (out[0] != '/') {
      const HChar* base_dir = VR_(get_startup_wd)();
      if (base_dir == NULL)
         vr_expand_error(option_name, format, "the working directory does not exist: use an absolute path");
      SizeT baseLen = VR_(strlen)(base_dir);
      HChar* absOut = VR_MALLOC(baseLen + 1 + len + 1);
      VR_(memcpy)(absOut, base_dir, baseLen);
      absOut[baseLen] = '/';
      VR_(memcpy)(absOut + baseLen + 1, out, len + 1);
      VR_(free)(out);
      out = absOut;
   }
   return out;
}

void vr_make_dir (const HChar* option_name, const HChar* path) {
   if (VR_(is_dir)(path))
      return;
   // the name is given to the shell between quotes
   if (VR_(strchr)(path, '\'') != NULL) {
      VR_(user_error)("%s=%s: impossible to create the directory (name with a quote)\n",
                      option_name, path);
   }
   SizeT size = VR_(strlen)(path) + 32;
   HChar* cmd = VR_MALLOC(size);
   VR_(snprintf)(cmd, size, "mkdir -p '%s'", path);
   VR_(umsg)("Cmd : %s\n", cmd);
   Int r = VR_(system)(cmd);
   VR_(free)(cmd);
   if (r != 0 || !VR_(is_dir)(path)) {
      VR_(user_error)("%s=%s: impossible to create the directory\n", option_name, path);
   }
}

/*--- Files written at the end of the process --------------------------*/

#define VR_EXPAND_OUTPUT_MAX 16
typedef struct {
   HChar** name;
   const HChar* option_name;
   HChar* format;
} Vr_ExpandOutput;
static Vr_ExpandOutput vr_expand_outputs[VR_EXPAND_OUTPUT_MAX];
static Int vr_expand_nb_outputs = 0;

void vr_expand_output_file_name (HChar** name, const HChar* option_name, const HChar* format) {
   Int i;
   for (i = 0; i < vr_expand_nb_outputs; i++) {
      if (vr_expand_outputs[i].name == name)
         break;
   }
   if (i == vr_expand_nb_outputs) {
      if (vr_expand_nb_outputs == VR_EXPAND_OUTPUT_MAX)
         VR_(tool_panic)("vr_expand_output_file_name: too many output files");
      vr_expand_nb_outputs++;
   } else {
      VR_(free)(vr_expand_outputs[i].format);
   }
   vr_expand_outputs[i].name = name;
   vr_expand_outputs[i].option_name = option_name;
   vr_expand_outputs[i].format = VR_(strdup)("vr.expand.output", format);
   if (*name != NULL)
      VR_(free)(*name);
   *name = vr_expand_file_name(option_name, format);
}

void vr_expand_after_fork (void) {
   for (Int i = 0; i < vr_expand_nb_outputs; i++) {
      Vr_ExpandOutput* o = &vr_expand_outputs[i];
      VR_(free)(*o->name);
      *o->name = vr_expand_file_name(o->option_name, o->format);
   }
}
