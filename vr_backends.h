
/*--------------------------------------------------------------------*/
/*--- Verrou: a FPU instrumentation tool.                          ---*/
/*--- Initialization and end of the backends.                      ---*/
/*---                                               vr_backends.h  ---*/
/*--------------------------------------------------------------------*/

/*
   This file is part of Verrou, a FPU instrumentation tool.

   Copyright (C) 2014-2026 EDF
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

#ifndef __VR_BACKENDS_H
#define __VR_BACKENDS_H

// Initialization and configuration of all the backends from the options,
// with their seed (vr.firstSeed) and their handlers
void vr_backends_init (void);
// Message of the selected backend and of its configuration (verbosity > 0)
void vr_backends_print_selected (void);
void vr_backends_finalize (void);

// Choice between the verrou and checkdenorm backends (vr_post_clo_init and
// the client request VERROU_SET_ROUNDING_MODE):
// - ftz, daz and dazftz are rounding modes of checkdenorm ;
Bool vr_isDenormMode (enum vr_RoundingMode mode);
// - the options which detect or count the denormals select checkdenorm ;
Bool vr_denormCheckRequested (void);
// - checkdenorm accepts these modes, nearest and native.
Bool vr_isCheckdenormMode (enum vr_RoundingMode mode);
// vr.ftz and vr.daz from the rounding mode
void vr_setDenormFlags (enum vr_RoundingMode mode);

#endif /* __VR_BACKENDS_H */
