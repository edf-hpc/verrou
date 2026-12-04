#pragma once

/* Output files of verrou and the processes created by fork without exec.

   The name of a file is the expansion of a format given by an option
   (vr_expand.h): a child of a fork expands it again, so that %p is its own
   pid, and never writes in the files of its parent.

   Files written during the execution: created by vr_output_open, written by
   vr_output_printf (buffered), closed at the end of the process by
   vr_output_close, or flushed by an exit before the end (VR_(exit),
   VR_(user_error), VR_(tool_panic): vr_output_flush_all). Before a fork,
   the parent flushes them; the child creates its own files only when it
   needs them, so that a child which calls exec creates no file. According to Vr_OutputFork, the file of the
   child:
   - VR_OUTPUT_FORK_EMPTY (logs, counters reset in the child): starts empty,
     created at the first write of the child (or by vr_output_close) ;
   - VR_OUTPUT_FORK_COPY (dictionaries written incrementally, whose entries
     known before the fork are not written again by the child): starts with
     the content of the file of the parent at the fork, followed by the
     writes of the child, kept in memory until vr_output_close.

   Files written at the end of the process (vr_output_end_file_name): only
   their name is expanded again in the child.

   A name which does not depend on the pid (no %p) is the same in the child:
   the child writes nothing in it (it would overwrite or mix the file of the
   parent), with a warning when it would have written it. The name of such a
   file written at the end becomes /dev/null in the child. */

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
