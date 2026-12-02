/* Exclusion rules (vr_exclude.c): sets of FNNAME OBJNAME rules, priority
   of the automatic rules, rule files, source lists */

#include "test_common.h"
#include "vr_exclude.h"

static Bool excluded (Vr_ExcludeSet* set, const char* fn, const char* obj, Bool* counted) {
   const HChar* fnPtr = fn;
   const HChar* objPtr = obj;
   return vr_excludeIRSB(set, &fnPtr, &objPtr, counted);
}

static void test_find (void) {
   Vr_ExcludeSet set;
   vr_initExcludeSet(&set);
   CHECK(vr_findExclude(&set, "f", "/lib/a.so") == NULL);

   vr_addExclude(&set, "f", "/lib/a.so", False, True);
   vr_addExclude(&set, "g*", "*", False, True);
   vr_addExclude(&set, "h", "/lib/?.so", False, True);

   Vr_Exclude* r = vr_findExclude(&set, "f", "/lib/a.so");
   CHECK(r != NULL && strcmp(r->fnname, "f") == 0 && !r->pattern);
   CHECK(vr_findExclude(&set, "f", "/lib/b.so") == NULL);
   r = vr_findExclude(&set, "gamma", "/any/obj");
   CHECK(r != NULL && strcmp(r->fnname, "g*") == 0 && r->pattern);
   CHECK(vr_findExclude(&set, "h", "/lib/b.so") != NULL);
   CHECK(vr_findExclude(&set, "h", "/lib/bb.so") == NULL);
   CHECK(vr_findExclude(&set, "xg", "/any") == NULL);

   // many exact rules (hash table): all found
   char fn[64];
   for (int i = 0; i < 5000; i++) {
      snprintf(fn, sizeof fn, "fn_%d", i);
      vr_addExclude(&set, fn, "/lib/b.so", False, True);
   }
   int found = 0;
   for (int i = 0; i < 5000; i++) {
      snprintf(fn, sizeof fn, "fn_%d", i);
      found += vr_findExclude(&set, fn, "/lib/b.so") != NULL;
   }
   CHECK(found == 5000);
   CHECK(vr_findExclude(&set, "fn_5000", "/lib/b.so") == NULL);

   VR_(verbosity) = 0; // no warning for the unused rules
   vr_freeExcludeSet(&set);
   VR_(verbosity) = 1;
   CHECK(set.all == NULL && set.patterns == NULL);
}

// Priority: automatic rules (not counted) first, then exact, then patterns
// (last added first)
static void test_priority (void) {
   Vr_ExcludeSet set;
   vr_initExcludeSet(&set);
   vr_addExclude(&set, "*", "/lib/libm.so.6", False, True);   // user pattern
   vr_addExclude(&set, "sin", "/lib/libm.so.6", False, True); // user exact
   Vr_Exclude* r = vr_findExclude(&set, "sin", "/lib/libm.so.6");
   CHECK(r != NULL && !r->pattern);           // exact before pattern

   vr_addExclude(&set, "a*", "*", False, True);
   vr_addExclude(&set, "ab*", "*", False, True);
   r = vr_findExclude(&set, "abc", "/x");
   CHECK(r != NULL && strcmp(r->fnname, "ab*") == 0); // last pattern first

   // automatic rule for libm (--libm=auto_exclude): first, even after the
   // user rules, and the user's equal rule (counted) does not prevent it
   VR_(verbosity) = 0;
   vr_addObjectIfMatchPattern(&set, "/lib/libm.so.6");
   r = vr_findExclude(&set, "sin", "/lib/libm.so.6");
   CHECK(r != NULL && !r->counted);
   r = vr_findExclude(&set, "cos", "/lib/libm.so.6");
   CHECK(r != NULL && !r->counted);

   // object opened again: no second automatic rule
   Vr_Exclude* before = set.all;
   vr_addObjectIfMatchPattern(&set, "/lib/libm.so.6");
   CHECK(set.all == before);
   // other objects
   vr_addObjectIfMatchPattern(&set, "/usr/lib/x86_64-linux-gnu/libquadmath.so.0");
   CHECK(set.all != before);
   before = set.all;
   vr_addObjectIfMatchPattern(&set, "/usr/lib/libblas.so.3");
   CHECK(set.all == before);
   vr_freeExcludeSet(&set);

   // exact rule not counted: before a counted pattern added after it
   vr_initExcludeSet(&set);
   vr_addExclude(&set, "k", "/lib/k.so", True, False);
   vr_addExclude(&set, "k*", "*", False, True);
   r = vr_findExclude(&set, "k", "/lib/k.so");
   CHECK(r != NULL && !r->pattern && !r->counted);
   r = vr_findExclude(&set, "kk", "/lib/k.so");
   CHECK(r != NULL && r->pattern);
   vr_freeExcludeSet(&set);
   VR_(verbosity) = 1;
}

static void test_excludeIRSB (void) {
   Vr_ExcludeSet set;
   vr_initExcludeSet(&set);
   VR_(verbosity) = 0;
   vr_addExclude(&set, "f", "*", False, True);
   vr_addPythonSymbols(&set);

   Bool counted = False;
   CHECK(!excluded(&set, "g", "/a", &counted));
   CHECK(counted);                             // not excluded: counted
   CHECK(excluded(&set, "f", "/a", &counted));
   CHECK(counted);                             // user rule: counted
   CHECK(set.patterns->used);                  // rule used
   CHECK(excluded(&set, "_Py_HashDouble", "/usr/bin/python3", &counted));
   CHECK(!counted);                            // automatic rule: not counted
   CHECK(excluded(&set, "f", "/a", NULL));

   // generated list: one rule per symbol
   Vr_ExcludeSet gen;
   vr_initExcludeSet(&gen);
   const HChar* fn = "f";
   const HChar* obj = "/a";
   vr_excludeIRSB_generate(&gen, &fn, &obj);
   vr_excludeIRSB_generate(&gen, &fn, &obj);
   CHECK(gen.all != NULL && gen.all->next == NULL);
   // a generated name containing * is an exact rule of the generated list
   fn = "operator*";
   vr_excludeIRSB_generate(&gen, &fn, &obj);
   vr_excludeIRSB_generate(&gen, &fn, &obj);
   CHECK(gen.all->next != NULL && gen.all->next->next == NULL);

   vr_freeExcludeSet(&gen);
   vr_freeExcludeSet(&set);
   VR_(verbosity) = 1;
}

static void test_files (void) {
   VR_(verbosity) = 0;
   const char* path = tmp_path("rules.exclude");
   write_file(path,
              "# comment\n"
              "f\t/lib/a.so\n"
              "\n"
              "g   /lib/b c.so  \n"          // spaces as separator, space in the object
              "h*\t*\n"
              "last\t/lib/last.so");          // no final \n
   Vr_ExcludeSet set;
   vr_initExcludeSet(&set);
   vr_loadExcludeSet(&set, path);
   CHECK(vr_findExclude(&set, "f", "/lib/a.so") != NULL);
   CHECK(vr_findExclude(&set, "g", "/lib/b c.so") != NULL);
   CHECK(vr_findExclude(&set, "hx", "/any") != NULL);
   CHECK(vr_findExclude(&set, "last", "/lib/last.so") != NULL);
   CHECK(vr_findExclude(&set, "comment", "") == NULL);

   // dump, then reload: same rules
   const char* dumpPath = tmp_path("dump.exclude");
   vr_dumpExcludeSet(&set, dumpPath);
   CHECK_STR(read_file(dumpPath),
             "last\t/lib/last.so\n"
             "h*\t*\n"
             "g\t/lib/b c.so\n"
             "f\t/lib/a.so\n");
   Vr_ExcludeSet set2;
   vr_initExcludeSet(&set2);
   vr_loadExcludeSet(&set2, dumpPath);
   int n1 = 0, n2 = 0;
   for (Vr_Exclude* e = set.all; e != NULL; e = e->next) n1++;
   for (Vr_Exclude* e = set2.all; e != NULL; e = e->next) {
      n2++;
      CHECK(vr_findExclude(&set, e->fnname, e->objname) != NULL);
   }
   CHECK(n1 == 4 && n2 == 4);

   // a comment as last line without \n is ignored
   write_file(path, "f\t/lib/a.so\n# final comment");
   Vr_ExcludeSet set3;
   vr_initExcludeSet(&set3);
   vr_loadExcludeSet(&set3, path);
   CHECK(set3.all != NULL && set3.all->next == NULL);

   vr_freeExcludeSet(&set);
   vr_freeExcludeSet(&set2);
   vr_freeExcludeSet(&set3);
   VR_(verbosity) = 1;
}

static void test_sources (void) {
   VR_(verbosity) = 0;
   Vr_IncludeSource* list = NULL;
   list = vr_addIncludeSource(list, "f", "a.c", 10);
   vr_includeSource_generate(&list, "f", "a.c", 10);   // already there
   vr_includeSource_generate(&list, "g", "a.c", 11);
   CHECK(list != NULL && list->next != NULL && list->next->next == NULL);
   CHECK(vr_includeSource(&list, "f", "a.c", 10));
   CHECK(!vr_includeSource(&list, "f", "a.c", 11));
   CHECK(!vr_includeSource(&list, "f", "b.c", 10));

   const char* path = tmp_path("sources.include");
   vr_dumpIncludeSourceList(list, path);
   CHECK_STR(read_file(path), "a.c\t11\tg\na.c\t10\tf\n");
   Vr_IncludeSource* list2 = vr_loadIncludeSourceList(NULL, path);
   CHECK(vr_includeSource(&list2, "g", "a.c", 11));
   CHECK(vr_includeSource(&list2, "f", "a.c", 10));

   // function name with spaces (C++ signature)
   write_file(path, "b.c 12   ns::f(int, double)\n");
   Vr_IncludeSource* list3 = vr_loadIncludeSourceList(NULL, path);
   CHECK(vr_includeSource(&list3, "ns::f(int, double)", "b.c", 12));

   CHECK(vr_includeSourceMutuallyExclusive(list, list3));
   fprintf(stderr, "(an error message is expected below)\n");
   CHECK(!vr_includeSourceMutuallyExclusive(list, list2));

   vr_freeIncludeSourceList(list);
   vr_freeIncludeSourceList(list2);
   vr_freeIncludeSourceList(list3);
   VR_(verbosity) = 1;
}

int main (void) {
   test_find();
   test_priority();
   test_excludeIRSB();
   test_files();
   test_sources();
   return test_report("test_exclude");
}
