
/*--------------------------------------------------------------------*/
/*--- Verrou: a FPU instrumentation tool.                          ---*/
/*--- Output files and fork (see vr_output.h).                     ---*/
/*---                                                 vr_output.c  ---*/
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

#include "vr_output.h"
#include "vr_expand.h"
#include <stdarg.h>

#define VR_OUTPUT_MODE (VR_S_IRUSR|VR_S_IWUSR|VR_S_IRGRP|VR_S_IROTH)

static void vr_output_warn_not_written (const HChar* option_name, const HChar* format,
                                        const HChar* name) {
   VR_(umsg)("Warning: %s=%s: the name does not depend on the pid (%%p): "
             "%s is not written by this process, created by fork\n",
             option_name, format, name);
}

/*--- Files written during the execution --------------------------------*/

#define VR_OUTPUT_BUFSIZE 8192

struct Vr_Output_ {
   const HChar* option_name;
   HChar* format;
   HChar* name;           // expansion of format in this process
   Int flags;             // flags of the creation
   Vr_OutputFork fork;
   Int fd;                // -1: not created in this process
   Bool sink;             // child of a fork, same name as the parent: not written
   HChar* buf;            // writes not in the file yet
   SizeT used;
   SizeT cap;
   Long size;             // bytes written in the file
   HChar* copy_from;      // COPY: file of the parent to copy at the creation...
   Long copy_size;        // ... its size at the fork
   Vr_Output* next;
};

static Vr_Output* vr_output_list = NULL;
// Process of the outputs: the child of VR_(fork) (no fork hook) does not
// flush them when it exits
static Int vr_output_pid = -1;

static void vr_output_write (Vr_Output* out, const HChar* buf, SizeT size) {
   while (size > 0) {
      Int n = VR_(write)(out->fd, buf, size > (1 << 30) ? (1 << 30) : (Int)size);
      if (n <= 0) {
         VR_(user_error)("%s: impossible to write in the file %s\n", out->option_name, out->name);
      }
      buf += n;
      size -= (SizeT)n;
      out->size += n;
   }
}

static void vr_output_flush (Vr_Output* out) {
   if (out->fd >= 0 && out->used > 0) {
      vr_output_write(out, out->buf, out->used);
      out->used = 0;
   }
}

// Beginning of the file of the parent, at the fork
static void vr_output_copy (Vr_Output* out) {
   Int src = VR_(fd_open)(out->copy_from, VR_O_RDONLY, 0);
   if (src < 0) {
      VR_(umsg)("Warning: %s: impossible to read %s (file of the parent process): %s starts without it\n",
                out->option_name, out->copy_from, out->name);
   } else {
      HChar buf[4096];
      Long left = out->copy_size;
      while (left > 0) {
         Int n = VR_(read)(src, buf, left < (Long)sizeof(buf) ? (Int)left : (Int)sizeof(buf));
         if (n <= 0) {
            break;
         }
         vr_output_write(out, buf, (SizeT)n);
         left -= n;
      }
      VR_(close)(src);
   }
   VR_(free)(out->copy_from);
   out->copy_from = NULL;
}

// Creation of the file in this process (the writes in memory follow)
static void vr_output_create (Vr_Output* out) {
   if (out->sink) {
      vr_output_warn_not_written(out->option_name, out->format, out->name);
      out->fd = VR_(fd_open)("/dev/null", VR_O_WRONLY, 0);
   } else {
      out->fd = VR_(fd_open)(out->name, out->flags, VR_OUTPUT_MODE);
   }
   if (out->fd < 0) {
      VR_(user_error)("%s: impossible to create the file %s\n", out->option_name, out->name);
   }
   out->size = 0;
   if (out->copy_from != NULL) {
      vr_output_copy(out);
   }
}

Vr_Output* vr_output_open (const HChar* option_name, const HChar* format,
                           Bool exclusive, Vr_OutputFork fork) {
   Vr_Output* out = VR_MALLOC(sizeof(Vr_Output));
   out->option_name = option_name;
   out->format = VR_STRDUP(format);
   out->name = vr_expand_file_name(option_name, format);
   out->flags = VR_O_WRONLY | VR_O_CREAT | (exclusive ? VR_O_EXCL : VR_O_TRUNC);
   out->fork = fork;
   out->sink = False;
   out->cap = VR_OUTPUT_BUFSIZE;
   out->buf = VR_MALLOC(out->cap);
   out->used = 0;
   out->copy_from = NULL;
   out->copy_size = 0;
   out->next = vr_output_list;
   vr_output_list = out;
   vr_output_pid = VR_(getpid)();
   vr_output_create(out);
   return out;
}

Vr_Output* vr_output_open_in_dir (const HChar* option_name, const HChar* dir,
                                  const HChar* basename,
                                  Bool exclusive, Vr_OutputFork fork) {
   if (dir == NULL) {
      return vr_output_open(option_name, basename, exclusive, fork);
   }
   vr_make_dir(option_name, dir);
   HChar* format = VR_MALLOC(VR_(strlen)(dir) + VR_(strlen)(basename) + 2);
   VR_(sprintf)(format, "%s/%s", dir, basename);
   Vr_Output* out = vr_output_open(option_name, format, exclusive, fork);
   VR_(free)(format);
   return out;
}

const HChar* vr_output_name (const Vr_Output* out) {
   return out->name;
}

static void vr_output_append (Vr_Output* out, const HChar* str, SizeT len) {
   if (out->fd < 0 && (out->fork == VR_OUTPUT_FORK_EMPTY || out->sink)) {
      vr_output_create(out);
   }
   if (out->fd >= 0) {
      if (out->used + len > out->cap) {
         vr_output_flush(out);
      }
      if (len > out->cap) {
         vr_output_write(out, str, len);
         return;
      }
   } else if (out->used + len > out->cap) {
      // COPY in a child: in memory until vr_output_close
      while (out->used + len > out->cap) {
         out->cap *= 2;
      }
      HChar* buf = VR_MALLOC(out->cap);
      VR_(memcpy)(buf, out->buf, out->used);
      VR_(free)(out->buf);
      out->buf = buf;
   }
   VR_(memcpy)(out->buf + out->used, str, len);
   out->used += len;
}

void vr_output_printf (Vr_Output* out, const HChar* format, ...) {
   HChar small[512];
   HChar* str = small;
   SizeT size = sizeof(small);
   SizeT len;
   while (True) {
      va_list vargs;
      va_start(vargs, format);
      len = (SizeT)VR_(vsnprintf)(str, (Int)size, format, vargs);
      va_end(vargs);
      if (len + 1 < size) {
         break; // not truncated (truncated: size with Valgrind, more with the libc)
      }
      if (str != small) {
         VR_(free)(str);
      }
      size = (len + 1 > size ? len + 1 : size) * 2;
      str = VR_MALLOC(size);
   }
   vr_output_append(out, str, len);
   if (str != small) {
      VR_(free)(str);
   }
}

void vr_output_close (Vr_Output* out) {
   if (out->fd < 0) {
      vr_output_create(out); // created at the latest at the end
   }
   vr_output_flush(out);
   VR_(close)(out->fd);
   Vr_Output** p = &vr_output_list;
   while (*p != out) {
      p = &(*p)->next;
   }
   *p = out->next;
   VR_(free)(out->format);
   VR_(free)(out->name);
   VR_(free)(out->buf);
   VR_(free)(out->copy_from);
   VR_(free)(out);
}

/*--- Files written at the end of the process --------------------------*/

#define VR_OUTPUT_END_MAX 16
typedef struct {
   HChar** name;
   const HChar* option_name;
   HChar* format;
   HChar* parent_name; // child of a fork, same name as the parent: not written
} Vr_OutputEnd;
static Vr_OutputEnd vr_output_ends[VR_OUTPUT_END_MAX];
static Int vr_output_nb_ends = 0;

void vr_output_end_file_name (HChar** name, const HChar* option_name, const HChar* format) {
   Int i;
   for (i = 0; i < vr_output_nb_ends; i++) {
      if (vr_output_ends[i].name == name)
         break;
   }
   if (i == vr_output_nb_ends) {
      if (vr_output_nb_ends == VR_OUTPUT_END_MAX)
         VR_(tool_panic)("vr_output_end_file_name: too many output files");
      vr_output_nb_ends++;
   } else {
      VR_(free)(vr_output_ends[i].format);
   }
   vr_output_ends[i].name = name;
   vr_output_ends[i].option_name = option_name;
   vr_output_ends[i].format = VR_STRDUP(format);
   vr_output_ends[i].parent_name = NULL;
   if (*name != NULL)
      VR_(free)(*name);
   *name = vr_expand_file_name(option_name, format);
}

/*--- Fork and end of the process ---------------------------------------*/

void vr_output_fork_pre (void) {
   // the buffers must not be written again by the child
   for (Vr_Output* out = vr_output_list; out != NULL; out = out->next) {
      vr_output_flush(out);
   }
}

void vr_output_fork_child (void) {
   vr_output_pid = VR_(getpid)();
   for (Vr_Output* out = vr_output_list; out != NULL; out = out->next) {
      Bool created = (out->fd >= 0 && !out->sink);
      if (out->fd >= 0) {
         VR_(close)(out->fd); // descriptor of the child only (buffer empty)
         out->fd = -1;
      }
      if (out->sink) {
         continue;
      }
      HChar* name = vr_expand_file_name(out->option_name, out->format);
      if (VR_(strcmp)(name, out->name) == 0) {
         VR_(free)(name);
         out->sink = True;
         out->used = 0; // a COPY in memory of the parent (fork of a child)
         VR_(free)(out->copy_from);
         out->copy_from = NULL;
         continue;
      }
      if (out->fork == VR_OUTPUT_FORK_COPY && created) {
         out->copy_from = out->name;
         out->copy_size = out->size;
      } else {
         // EMPTY, or COPY of a child not created: the file of an ancestor
         // and the writes in memory of the parent are kept
         VR_(free)(out->name);
      }
      out->name = name;
   }

   for (Int i = 0; i < vr_output_nb_ends; i++) {
      Vr_OutputEnd* o = &vr_output_ends[i];
      if (o->parent_name != NULL) {
         continue;
      }
      HChar* name = vr_expand_file_name(o->option_name, o->format);
      if (VR_(strcmp)(name, *o->name) == 0) {
         VR_(free)(name);
         o->parent_name = *o->name;
         *o->name = VR_STRDUP("/dev/null");
      } else {
         VR_(free)(*o->name);
         *o->name = name;
      }
   }
}

void vr_output_flush_all (void) {
   if (vr_output_pid != VR_(getpid)()) {
      return;
   }
   vr_output_pid = -1; // once: an error of a write exits again
   for (Vr_Output* out = vr_output_list; out != NULL; out = out->next) {
      if (out->fd < 0) {
         vr_output_create(out); // as vr_output_close
      }
      vr_output_flush(out);
   }
}

void vr_output_fini (void) {
   for (Int i = 0; i < vr_output_nb_ends; i++) {
      Vr_OutputEnd* o = &vr_output_ends[i];
      if (o->parent_name != NULL) {
         vr_output_warn_not_written(o->option_name, o->format, o->parent_name);
      }
   }
}
