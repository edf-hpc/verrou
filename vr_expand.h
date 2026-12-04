#pragma once

/* Expansion of the file names given in verrou options (and of the names of
   the files verrou generates), the same for all the frontends:
   - %p: pid of the process ;
   - %n: sequence number in the process (1, 2, ...) ;
   - %q{VAR}: value of the environment variable VAR (error if not set) ;
   - %%: % ;
   a relative name is prefixed by the working directory at the start of the
   process. A name beginning with ~ (not expanded by the shell) and any other
   % sequence are user errors (VR_(user_error), with the option).

   Returns a string allocated with VR_(malloc). */

#include "vr_sys.h"

HChar* vr_expand_file_name (const HChar* option_name, const HChar* format);
