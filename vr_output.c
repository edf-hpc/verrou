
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

typedef enum {
   VR_OUTPUT_OPEN,      // file created by this process: writes buffered
   VR_OUTPUT_DEFERRED,  // child of a fork, EMPTY: created at the first write
   VR_OUTPUT_IN_MEMORY, // child of a fork, COPY: writes kept in memory, file
                        // created at the end (after the copy of the parent's file)
   VR_OUTPUT_SINK       // child of a fork, same name as the parent: not written
} Vr_OutputState;

struct Vr_Output_ {
   const HChar* option_name;
   HChar* format;
   HChar* name;           // expansion of format in this process
   Int flags;             // open flags of the creation
   Vr_OutputFork fork;
   Vr_OutputState state;
   Int fd;                // VR_OUTPUT_OPEN only
   Bool warned;           // VR_OUTPUT_SINK: warning already printed
   HChar* buf;            // writes not in the file yet
   SizeT used;
   SizeT cap;
   Long size;             // bytes written in the file
   HChar* copy_from;      // parent's file, copied at the creation...
   Long copy_size;        // ... its size at the fork
   Vr_Output* next;
};

static Vr_Output* vr_output_list = NULL;
// Process owning the outputs: a VR_(fork) child (no fork hook) does not
// flush them when it exits
static Int vr_output_pid = -1;

static void vr_output_write (Vr_Output* out, const HChar* buf, SizeT size) {
   while (size > 0) {
      // VR_(write) takes and returns an Int: at most 1 GiB per call
      const SizeT maxChunk = 1024 * 1024 * 1024;
      Int n = VR_(write)(out->fd, buf, (Int)(size > maxChunk ? maxChunk : size));
      if (n <= 0) {
         VR_(user_error)("%s: impossible to write in the file %s\n", out->option_name, out->name);
      }
      buf += n;
      size -= (SizeT)n;
      out->size += n;
   }
}

static void vr_output_flush (Vr_Output* out) {
   if (out->state == VR_OUTPUT_OPEN && out->used > 0) {
      vr_output_write(out, out->buf, out->used);
      out->used = 0;
   }
}

static void vr_output_warn_sink (Vr_Output* out) {
   if (!out->warned) {
      vr_output_warn_not_written(out->option_name, out->format, out->name);
      out->warned = True;
   }
}

// Beginning of the parent's file, at the fork
static void vr_output_copy_parent (Vr_Output* out) {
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

// Creation of the file in this process (the buffer follows)
static void vr_output_create (Vr_Output* out) {
   out->fd = VR_(fd_open)(out->name, out->flags, VR_OUTPUT_MODE);
   if (out->fd < 0) {
      VR_(user_error)("%s: impossible to create the file %s\n", out->option_name, out->name);
   }
   out->state = VR_OUTPUT_OPEN;
   out->size = 0;
   if (out->copy_from != NULL) {
      vr_output_copy_parent(out);
   }
}

// Everything written so far is in the file (end of the process)
static void vr_output_complete (Vr_Output* out) {
   switch (out->state) {
   case VR_OUTPUT_SINK:
      vr_output_warn_sink(out);
      return;
   case VR_OUTPUT_DEFERRED:
   case VR_OUTPUT_IN_MEMORY:
      vr_output_create(out); // created at the latest at the end
      break;
   case VR_OUTPUT_OPEN:
      break;
   }
   vr_output_flush(out);
}

Vr_Output* vr_output_open (const HChar* option_name, const HChar* format,
                           Bool exclusive, Vr_OutputFork fork) {
   Vr_Output* out = VR_MALLOC(sizeof(Vr_Output));
   out->option_name = option_name;
   out->format = VR_STRDUP(format);
   out->name = vr_expand_file_name(option_name, format);
   out->flags = VR_O_WRONLY | VR_O_CREAT | (exclusive ? VR_O_EXCL : VR_O_TRUNC);
   out->fork = fork;
   out->warned = False;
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

// Output directory: created with its parents (mkdir -p) if it does not
// exist, user error if it is impossible
static void vr_make_dir (const HChar* option_name, const HChar* path) {
   if (VR_(is_dir)(path)) return;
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

// VR_OUTPUT_IN_MEMORY: the buffer grows until the end
static void vr_output_reserve (Vr_Output* out, SizeT needed) {
   if (needed <= out->cap) {
      return;
   }
   while (out->cap < needed) {
      out->cap *= 2;
   }
   HChar* buf = VR_MALLOC(out->cap);
   VR_(memcpy)(buf, out->buf, out->used);
   VR_(free)(out->buf);
   out->buf = buf;
}

static void vr_output_append (Vr_Output* out, const HChar* str, SizeT len) {
   switch (out->state) {
   case VR_OUTPUT_SINK:
      vr_output_warn_sink(out);
      return;
   case VR_OUTPUT_IN_MEMORY:
      vr_output_reserve(out, out->used + len);
      break;
   case VR_OUTPUT_DEFERRED:
      vr_output_create(out);
      /* fall through */
   case VR_OUTPUT_OPEN:
      if (out->used + len > out->cap) {
         vr_output_flush(out);
      }
      if (len > out->cap) {
         vr_output_write(out, str, len);
         return;
      }
      break;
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
   vr_output_complete(out);
   if (out->state == VR_OUTPUT_OPEN) {
      VR_(close)(out->fd);
   }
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
   HChar** name;          // caller's variable: the name to write
   const HChar* option_name;
   HChar* format;
   HChar* not_written;    // child of a fork, same name as the parent: this
                          // name, and *name is /dev/null
} Vr_OutputEnd;
static Vr_OutputEnd vr_output_ends[VR_OUTPUT_END_MAX];
static Int vr_output_nb_ends = 0;

void vr_output_end_file_name (HChar** name, const HChar* option_name, const HChar* format) {
   Int i;
   for (i = 0; i < vr_output_nb_ends; i++) {
      if (vr_output_ends[i].name == name) {
         break;
      }
   }
   if (i == vr_output_nb_ends) {
      if (vr_output_nb_ends == VR_OUTPUT_END_MAX) {
         VR_(tool_panic)("vr_output_end_file_name: too many output files");
      }
      vr_output_nb_ends++;
   } else {
      VR_(free)(vr_output_ends[i].format);
   }
   vr_output_ends[i].name = name;
   vr_output_ends[i].option_name = option_name;
   vr_output_ends[i].format = VR_STRDUP(format);
   vr_output_ends[i].not_written = NULL;
   if (*name != NULL) {
      VR_(free)(*name);
   }
   *name = vr_expand_file_name(option_name, format);
}

/*--- Fork and end of the process ---------------------------------------*/

void vr_output_fork_pre (void) {
   // the buffers must not be written again by the child
   for (Vr_Output* out = vr_output_list; out != NULL; out = out->next) {
      vr_output_flush(out);
   }
}

// In the child: the parent's file stays the parent's one
static void vr_output_fork_child_file (Vr_Output* out) {
   Vr_OutputState parent_state = out->state;
   if (parent_state == VR_OUTPUT_OPEN) {
      VR_(close)(out->fd); // the child's descriptor only (buffer empty)
   }
   out->warned = False;
   if (parent_state == VR_OUTPUT_SINK) {
      return;
   }

   HChar* name = vr_expand_file_name(out->option_name, out->format);
   if (VR_(strcmp)(name, out->name) == 0) {
      VR_(free)(name);
      out->state = VR_OUTPUT_SINK;
      out->used = 0; // the parent's writes in memory: not the child's ones
      VR_(free)(out->copy_from);
      out->copy_from = NULL;
      return;
   }

   if (out->fork == VR_OUTPUT_FORK_EMPTY) {
      out->state = VR_OUTPUT_DEFERRED;
      VR_(free)(out->name);
   } else if (parent_state == VR_OUTPUT_OPEN) {
      // the parent's file is the beginning of the child's one
      out->state = VR_OUTPUT_IN_MEMORY;
      out->copy_from = out->name;
      out->copy_size = out->size;
   } else {
      // parent in memory too (fork of a child): its copy_from and its writes
      // in memory are the beginning of the child's file
      VR_(free)(out->name);
   }
   out->name = name;
}

// In the child: a name which does not depend on the pid is not written
static void vr_output_fork_child_end (Vr_OutputEnd* o) {
   if (o->not_written != NULL) {
      return;
   }
   HChar* name = vr_expand_file_name(o->option_name, o->format);
   if (VR_(strcmp)(name, *o->name) == 0) {
      VR_(free)(name);
      o->not_written = *o->name;
      *o->name = VR_STRDUP("/dev/null");
   } else {
      VR_(free)(*o->name);
      *o->name = name;
   }
}

void vr_output_fork_child (void) {
   vr_output_pid = VR_(getpid)();
   for (Vr_Output* out = vr_output_list; out != NULL; out = out->next) {
      vr_output_fork_child_file(out);
   }
   for (Int i = 0; i < vr_output_nb_ends; i++) {
      vr_output_fork_child_end(&vr_output_ends[i]);
   }
}

void vr_output_flush_all (void) {
   if (vr_output_pid != VR_(getpid)()) {
      return;
   }
   vr_output_pid = -1; // once: an error of a write exits again
   for (Vr_Output* out = vr_output_list; out != NULL; out = out->next) {
      vr_output_complete(out);
   }
}

void vr_output_fini (void) {
   for (Int i = 0; i < vr_output_nb_ends; i++) {
      Vr_OutputEnd* o = &vr_output_ends[i];
      if (o->not_written != NULL) {
         vr_output_warn_not_written(o->option_name, o->format, o->not_written);
      }
   }
}
