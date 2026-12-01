#pragma once

// --trace and --trace-exclude: sets of FNNAME OBJNAME rules (vr_exclude.h)
void vr_freeIncludeExcludeTraceSet (Vr_ExcludeSet* set);
void vr_loadIncludeExcludeTraceSet (Vr_ExcludeSet* set, const HChar * fname);
Bool vr_includeTraceIRSB (const HChar** fnname, const HChar **objname);
