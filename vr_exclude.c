
/*--------------------------------------------------------------------*/
/*--- Verrou: a FPU instrumentation tool.                          ---*/
/*--- This file contains code allowing to exclude some symbols     ---*/
/*--- from the instrumentation.                                    ---*/
/*---                                                 vr_exclude.c ---*/
/*--------------------------------------------------------------------*/

/*
   This file is part of Verrou, a FPU instrumentation tool.

   Copyright (C) 2014-2021 EDF
     F. Févotte     <francois.fevotte@edf.fr>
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

#include "vr_main.h"
#include "vr_exclude.h"

#include "pub_tool_seqmatch.h"

#define LINE_SIZEMAX VR_FNNAME_BUFSIZE

#define UNAMED_FUNCTION_VERROU "unamed_function_verrou"
#define UNAMED_OBJECT_VERROU "unamed_object_verrou"

static Bool vr_isPattern (const HChar* str) {
  return VG_(strchr)(str, '*') != NULL || VG_(strchr)(str, '?') != NULL;
}

static UInt vr_excludeHash (const HChar* fnname, const HChar* objname) {
  UInt h = 2166136261u; // FNV-1a on fnname, tab, objname
  const HChar* s;
  for (s = fnname; *s != 0; s++) h = (h ^ (UChar)*s) * 16777619u;
  h = (h ^ (UChar)'\t') * 16777619u;
  for (s = objname; *s != 0; s++) h = (h ^ (UChar)*s) * 16777619u;
  return h % VR_EXCLUDE_HASH_SIZE;
}

void vr_initExcludeSet (Vr_ExcludeSet* set) {
  VG_(memset)(set, 0, sizeof(Vr_ExcludeSet));
}

void vr_addExclude (Vr_ExcludeSet* set, const HChar * fnname, const HChar * objname, Bool used, Bool counted) {
  Vr_Exclude * cell = VG_(malloc)("vr.addExclude.1", sizeof(Vr_Exclude));
  cell->fnname  = VG_(strdup)("vr.addExclude.2", fnname);
  cell->objname = VG_(strdup)("vr.addExclude.3", objname);
  cell->used    = used;
  cell->counted = counted;
  cell->pattern = vr_isPattern(fnname) || vr_isPattern(objname);
  cell->next    = set->all;
  set->all      = cell;
  if (cell->pattern) {
    cell->nextFind = set->patterns;
    set->patterns  = cell;
  } else {
    UInt h = vr_excludeHash(fnname, objname);
    cell->nextFind = set->exact[h];
    set->exact[h]  = cell;
  }
}

// first rule of a chain (nextFind) whose fnname and objname are exactly the
// given strings
static Vr_Exclude *
vr_findInChain (Vr_Exclude * exclude, const HChar * fnname, const HChar * objname) {
  for ( ; exclude != NULL ; exclude = exclude->nextFind) {
    if (VG_(strcmp)(exclude->fnname, fnname) == 0
        && VG_(strcmp)(exclude->objname, objname) == 0)
      return exclude;
  }
  return NULL;
}

// rule whose fnname and objname are exactly the given strings (no wildcard
// interpretation): generated list, duplicates of the automatic rules
static Vr_Exclude *
vr_findExcludeExact (const Vr_ExcludeSet* set, const HChar * fnname, const HChar * objname) {
  return vr_findInChain(vr_isPattern(fnname) || vr_isPattern(objname) ?
                        set->patterns : set->exact[vr_excludeHash(fnname, objname)],
                        fnname, objname);
}

// rule matching the symbol (in the patterns, * matches any sequence of
// characters, ? any character). Priority: the automatic rules (not counted:
// --libm=auto_exclude, --python=auto_exclude), then the exact rules, then the
// patterns, the last added first. The automatic rules are added after the
// rules of the user: with the priority by order of the former list, they
// already came first.
Vr_Exclude *
vr_findExclude (const Vr_ExcludeSet* set, const HChar * fnname, const HChar * objname) {
  Vr_Exclude * exact = vr_findInChain(set->exact[vr_excludeHash(fnname, objname)], fnname, objname);
  if (exact != NULL && !exact->counted)
    return exact;
  Vr_Exclude * firstPattern = NULL;
  Vr_Exclude * exclude;
  for (exclude = set->patterns ; exclude != NULL ; exclude = exclude->nextFind) {
    if (VG_(string_match)(exclude->fnname, fnname)
        && VG_(string_match)(exclude->objname, objname)) {
      if (!exclude->counted)
        return exclude;
      if (firstPattern == NULL)
        firstPattern = exclude;
    }
  }
  return exact != NULL ? exact : firstPattern;
}

void vr_freeExcludeSet (Vr_ExcludeSet* set) {
  Vr_Exclude* list = set->all;
  while (list != NULL) {
    if(!list->used && (VG_(clo_verbosity) >0)){
        VG_(umsg)("Warning exclude unused: %s\t%s\n", list->fnname,  list->objname );
    }
    Vr_Exclude *next = list->next;
    VG_(free)(list->fnname);
    VG_(free)(list->objname);
    VG_(free)(list);
    list = next;
  }
  vr_initExcludeSet(set);
}

void
vr_dumpExcludeSet (const Vr_ExcludeSet* set, const HChar* fname) {
  Int fd = VG_(fd_open)(fname,
			VKI_O_CREAT|VKI_O_TRUNC|VKI_O_WRONLY,
			VKI_S_IRUSR|VKI_S_IWUSR|VKI_S_IRGRP|VKI_S_IWGRP);
  if (VG_(clo_verbosity) >0){
    VG_(umsg)("Dumping exclusions list to `%s'... ", fname);
  }
  if (fd == -1) {
    VG_(umsg)("Error (open) while dumping exclusions list to '%s'!\n",fname);
    return;
  }

  Vr_Exclude * exclude;
  for (exclude = set->all ; exclude != NULL ; exclude = exclude->next) {
    VG_(write)(fd, exclude->fnname, VG_(strlen)(exclude->fnname));
    VG_(write)(fd, "\t", 1);
    VG_(write)(fd, exclude->objname, VG_(strlen)(exclude->objname));
    VG_(write)(fd, "\n", 1);
  }

  VG_(close)(fd);
  if(VG_(clo_verbosity) >0){
     VG_(umsg)("OK.\n");
  }
}

void vr_loadExcludeSet (Vr_ExcludeSet* set, const HChar * fname) {
  if (VG_(clo_verbosity) >0){
     VG_(umsg)("Loading exclusions list from `%s'... ", fname);
  }
  Int fd = VG_(fd_open)(fname,VKI_O_RDONLY, 0);
  if (fd == -1) {
     VG_(umsg)("\nError while loading exclusions list from `%s'\n", fname);
     VG_(tool_panic)("ERROR (open)\n");
  }

  SizeT nLine = LINE_SIZEMAX;
  HChar *line = VG_(malloc)("vr.loadExcludes.1", nLine*sizeof(HChar));
  Int lineno = 0;

  while (! VG_(get_line (fd, &line, &nLine, &lineno))) {
    if( *line== '#'){ //Workaround : VG_(get_line) can return a comment line for the last line without \n
       continue;
    }
    HChar * c;
    // Skip non-blank characters
    for (c = line;
	 c<line+LINE_SIZEMAX && *c != 0 && *c != '\t' && *c != ' ';
	 ++c) {}
    if (*c == 0 || c>line+LINE_SIZEMAX-1) {
      VG_(umsg)("ERROR (parse) :%s \n",line);
      VG_(tool_panic)("invalid exclude list file");
      continue;
    }
    *c = 0;

    // Skip blank characters
    for (++c;
	 c<line+LINE_SIZEMAX && *c != 0 && (*c == '\t' || *c == ' ');
	 ++c) {}

    vr_addExclude (set,
		   line, /*fnname=*/
		   c,/*objname*/
		   False,/*used*/
		   True /*counted*/
		   );
  }

  VG_(free)(line);
  VG_(close)(fd);
  if (VG_(clo_verbosity) >0){
     VG_(umsg)("OK.\n");
  }
}


void vr_addObjectIfMatchPattern(Vr_ExcludeSet* set, const HChar* objName){
  static const HChar libmPattern1[]="*libm.so*";
  static const HChar libmPattern2[]="*libm-*.so*";
  static const HChar libumathPattern[]="*umath.cpython*.so*";
  static const HChar libinterlibmPattern1[]="*interlibmath.so";
  static const HChar libinterlibmPattern2[]="*vgpreload_verrou-*.so";
  static const HChar libquadmathPattern[]="*libquadmath*.so*";
  static const HChar libgccPattern[]="*libgcc_s*.so*";

#define LIB_NB_PATTERN 7
  const HChar* libPattern[LIB_NB_PATTERN]={libmPattern1, libmPattern2,
					   libumathPattern,
					   libinterlibmPattern1, libinterlibmPattern2,
					   libquadmathPattern,
					   libgccPattern};
  const HChar star[]="*";
  for(int i=0; i< LIB_NB_PATTERN; i++){
    if( VG_(string_match)(libPattern[i],objName)){
       Vr_Exclude* existing=vr_findExcludeExact(set, star, objName);
       if(existing!=NULL && !existing->counted){
          return; // object opened again (an equal rule of the user is counted: the automatic one is added)
       }
       if(VG_(clo_verbosity) >0){
          VG_(umsg)("EXCLUDE DETECTED: %s\n",objName);
       }
       vr_addExclude (set, star, objName,False,False);
       return;
    }
  }
}

void vr_addPythonSymbols(Vr_ExcludeSet* set){
   const HChar star[]="*";
   //With True False : the symbol are silently excluded
   vr_addExclude (set, "_Py_dg_dtoa", star, True, False);
   vr_addExclude (set, "_Py_dg_dtoa.cold", star, True, False);
   vr_addExclude (set, "_Py_dg_strtod", star, True, False);
   vr_addExclude (set, "_Py_HashDouble", star, True, False);
   vr_addExclude (set, "PyLong_FromDouble", star, True, False);
   vr_addExclude (set, "PyLong_FromString", star, True, False);
   vr_addExclude (set, "PyByteArray_Resize", star, True, False);
   vr_addExclude (set, "_PyTime_AsSecondsDouble",star,True,False);
   vr_addExclude (set, "PyTime_AsSecondsDouble", star, True,False);
   vr_addExclude (set, "_Py_hashtable_set",star,True,False);
   vr_addExclude (set, "hashtable_rehash.lto_priv.0",star,True,False);
}



Bool vr_excludeIRSB (const HChar** fnnamePtr, const HChar **objnamePtr, Bool* counted) {

  // Never exclude functions / objects unless they are explicitly listed
  Vr_Exclude *exclude = vr_findExclude (&vr.exclude, *fnnamePtr, *objnamePtr);
  if (exclude == NULL) {
    if(counted !=NULL){
      *counted=True;
    }
    return False;
  }

  if(counted !=NULL){
    *counted=exclude->counted;
  }
  // Inform the first time a rule is used
  if (!exclude->used) {
     if(VG_(clo_verbosity) >0){
        VG_(umsg)("Using exclusion rule: %s\t%s\n", exclude->fnname, exclude->objname);
     }
     exclude->used = True;
  }

  return True;
}


void
vr_excludeIRSB_generate (const HChar** fnnamePtr, const HChar **objnamePtr) {

  // Never exclude functions / objects unless they are explicitly listed
  Vr_Exclude *exclude = vr_findExcludeExact (&vr.gen_exclude, *fnnamePtr, *objnamePtr);
  if(exclude==NULL){
    vr_addExclude (&vr.gen_exclude, *fnnamePtr, *objnamePtr,
		   True , True/* Normally not used */);
  }
}



Vr_IncludeSource*
vr_addIncludeSource (Vr_IncludeSource* list, const HChar* fnname,
		     const HChar * filename, UInt linenum) {
  Vr_IncludeSource * cell = VG_(malloc)("vr.addIncludeSource.1", sizeof(Vr_IncludeSource));
  cell->fnname   = VG_(strdup)("vr.addIncludeSource.2", fnname);
  cell->filename = VG_(strdup)("vr.addIncludeSource.3", filename);
  cell->linenum  = linenum;
  cell->next     = list;
  return cell;
}

static Vr_IncludeSource *
vr_findIncludeSource (Vr_IncludeSource* list,
		      const HChar* fnname,
		      const HChar * filename, UInt linenum) {
  Vr_IncludeSource * cell;
  for (cell = list ; cell != NULL ; cell = cell->next) {
    if (cell->linenum != linenum)
      continue;

    if (VG_(strcmp)(cell->filename, filename) != 0)
      continue;

    if (VG_(strcmp)(cell->fnname, fnname) != 0)
      continue;

    return cell;
  }

  return NULL;
}

void vr_freeIncludeSourceList (Vr_IncludeSource* list) {
  while (list != NULL) {
    Vr_IncludeSource *next = list->next;
    VG_(free)(list->fnname);
    VG_(free)(list->filename);
    VG_(free)(list);
    list = next;
  }
}

void vr_dumpIncludeSourceList (Vr_IncludeSource * list,
			       const HChar * fname) {
  Int fd = VG_(fd_open)(fname,
			VKI_O_CREAT|VKI_O_TRUNC|VKI_O_WRONLY,
			VKI_S_IRUSR|VKI_S_IWUSR|VKI_S_IRGRP|VKI_S_IWGRP);
  if(VG_(clo_verbosity) >0){
     VG_(umsg)("Dumping list of included sources to `%s'... ", fname);
  }
  if (fd == -1) {
     VG_(umsg)("ERROR open(%s)\n",fname);
    return;
  }

  HChar linenum_[256];
  Vr_IncludeSource * cell;
  for (cell = list ; cell != NULL ; cell = cell->next) {
    VG_(write)(fd, cell->filename, VG_(strlen)(cell->filename));
    VG_(write)(fd, "\t", 1);
    VG_(snprintf)(linenum_, 255, "%u", cell->linenum);
    VG_(write)(fd, linenum_, VG_(strlen)(linenum_));
    VG_(write)(fd, "\t", 1);
    VG_(write)(fd, cell->fnname, VG_(strlen)(cell->fnname));
    VG_(write)(fd, "\n", 1);
  }
  VG_(close)(fd);
  if(VG_(clo_verbosity) >0){
     VG_(umsg)("OK.\n");
  }
}

Vr_IncludeSource *
vr_loadIncludeSourceList (Vr_IncludeSource * list, const HChar * fname) {
  if(VG_(clo_verbosity) >0){
     VG_(umsg)("Loading list of included sources from `%s'... ", fname);
  }
  Int fd = VG_(fd_open)(fname,VKI_O_RDONLY, 0);
  if (fd == -1) {
    VG_(umsg)("\nError while loading list of included sources from `%s'\n", fname);
    VG_(tool_panic)("ERROR (open)\n");
    return list;
  }

  SizeT nLine = LINE_SIZEMAX ;
  HChar *line = VG_(malloc)("vr.loadIncludeSources.1", nLine*sizeof(HChar));
  Int lineno = 0;

  while (! VG_(get_line (fd, &line, &nLine, &lineno))) {
    if( *line== '#'){//Workaround : VG_(get_line) can return a comment line for the last line without \n
       continue;
    }
    HChar * c;
    HChar* filename = line;
    // Skip non-blank characters
    for (c = line;
	 c<line+LINE_SIZEMAX && *c != 0 && *c != '\t' && *c != ' ';
	 ++c) {}
    if (*c == 0 || c>line+LINE_SIZEMAX-1) {
      VG_(umsg)("ERROR (parse1) : %s\n",line);
      VG_(tool_panic)("invalid load source list file");
      continue;
    }
    *c = 0;

    // Skip blank characters
    for (++c;
	 c<line+LINE_SIZEMAX && *c != 0 && (*c == '\t' || *c == ' ');
	 ++c) {}
    HChar* linenum_ = c;
    // Skip non-blank characters
    for (;
	 c<line+LINE_SIZEMAX && *c != 0 && *c != '\t' && *c != ' ';
	 ++c) {}
    if (c>line+LINE_SIZEMAX-1) {
      VG_(umsg)("ERROR (parse2) : %s\n",line);
      VG_(tool_panic)("invalid load source list file");
      continue;
    }
    if (*c!=0) {
      *c = 0;
      ++c;
    }
    UInt linenum = VG_(strtoull10)(linenum_,NULL);

    // Skip blank characters
    for (;
	 c<line+LINE_SIZEMAX && *c != 0 && (*c == '\t' || *c == ' ');
	 ++c) {}
    HChar* fnname = c;
    if (*fnname == 0) {
      VG_(umsg)("ERROR (parse3: missing fnname) : %s\t%u (line %d of %s)\n",filename,linenum,lineno,fname);
      VG_(tool_panic)("invalid load source list file");
      continue;
    }

    list = vr_addIncludeSource (list,fnname,filename,linenum);
  }

  VG_(free)(line);
  VG_(close)(fd);
  if(VG_(clo_verbosity) >0){
     VG_(umsg)("OK.\n");
  }
  return list;
}

void
vr_includeSource_generate (Vr_IncludeSource** list,
			   const HChar* fnname,
			   const HChar* filename, UInt linenum){
  if (vr_findIncludeSource(*list, fnname, filename, linenum) == NULL) {
    *list = vr_addIncludeSource (*list, fnname, filename, linenum);
  }
}

Bool
vr_includeSource (Vr_IncludeSource** list,
		  const HChar* fnname, const HChar* filename, UInt linenum) {
  return vr_findIncludeSource(*list, fnname, filename, linenum) != NULL;
}



Bool vr_includeSourceMutuallyExclusive( Vr_IncludeSource* listInclude,
					Vr_IncludeSource* listExclude){
  Bool res=True;
  Vr_IncludeSource * cell;
  for (cell = listInclude ; cell != NULL ; cell = cell->next) {
    if(vr_findIncludeSource(listExclude, cell->fnname, cell->filename, cell->linenum)!=NULL){
      VG_(umsg)("Error : a line is included and excluded : %s : %s : %u\n",cell->fnname, cell->filename, cell->linenum);
      res=False;
    }
  }
  return res;
}
