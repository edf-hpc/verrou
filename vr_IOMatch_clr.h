#pragma once

void vr_IOmatch_clr_init (const HChar * fileName);
void vr_IOmatch_clr_checkmatch(const HChar* writeLine, SizeT size);
void vr_IOmatch_clr_finalize (void);
// Child of a fork: the counts of the patterns restart from 0 (the state is kept)
void vr_IOmatch_clr_reset_after_fork (void);
