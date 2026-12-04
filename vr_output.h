#pragma once

/* Verrou output files, and processes created by fork without exec.

   A file name is the expansion of an option's format (vr_expand.h). A fork
   child expands it again, so that %p is its own pid: it never writes in its
   parent's files.

   Files written during the execution: vr_output_open creates them,
   vr_output_printf writes them (buffered), vr_output_close closes them at
   the end of the process. An early exit (VR_(exit), VR_(user_error),
   VR_(tool_panic)) flushes them with vr_output_flush_all. The parent
   flushes them before a fork. The child creates its own files only when it
   needs them, so a child which calls exec creates no file. The child's file
   depends on Vr_OutputFork:
   - VR_OUTPUT_FORK_EMPTY (logs, counters reset in the child): starts empty,
     created at the child's first write (or by vr_output_close) ;
   - VR_OUTPUT_FORK_COPY (dictionaries written incrementally: the child does
     not write again the entries known before the fork): starts with the
     parent's file as it was at the fork, followed by the child's writes,
     kept in memory until vr_output_close.

   Files written at the end of the process (vr_output_end_file_name): the
   child only expands their name again.

   A name without %p is the same in the child: the child writes nothing in
   it (it would overwrite or mix its parent's file), and warns when it would
   have written it. Such a file written at the end is named /dev/null in the
   child. */

#include "vr_sys.h"

typedef enum {
   VR_OUTPUT_FORK_EMPTY,
   VR_OUTPUT_FORK_COPY
} Vr_OutputFork;

typedef struct Vr_Output_ Vr_Output;

/* Creates the file (O_EXCL if exclusive, else O_TRUNC); error of the user
   if it is impossible. */
Vr_Output* vr_output_open (const HChar* option_name, const HChar* format,
                           Bool exclusive, Vr_OutputFork fork);
/* File basename (a format) in the directory dir, created if needed, or in
   the current directory if dir is NULL. */
Vr_Output* vr_output_open_in_dir (const HChar* option_name, const HChar* dir,
                                  const HChar* basename,
                                  Bool exclusive, Vr_OutputFork fork);
__attribute__((format(printf, 2, 3)))
void vr_output_printf (Vr_Output* out, const HChar* format, ...);
const HChar* vr_output_name (const Vr_Output* out);
void vr_output_close (Vr_Output* out);

/* *name is set to the expansion of format (VR_(malloc)); a second call
   with the same name replaces the first one. */
void vr_output_end_file_name (HChar** name, const HChar* option_name, const HChar* format);

/* Fork without exec (vr_events.h) and end of the process (before the files
   written at the end). */
void vr_output_fork_pre (void);
void vr_output_fork_child (void);
void vr_output_fini (void);
