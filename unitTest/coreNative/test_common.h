/* Minimal test framework of the native tests of the core */
#pragma once

#include "vr_sys.h"

static int vr_test_failures = 0;
static int vr_test_checks = 0;

#define CHECK(cond) do {                                                  \
      vr_test_checks++;                                                  \
      if (!(cond)) {                                                     \
         vr_test_failures++;                                             \
         fprintf(stderr, "%s:%d: FAILED: %s\n", __FILE__, __LINE__, #cond); \
      }                                                                  \
   } while (0)

#define CHECK_STR(a, b) do {                                              \
      const char* va_ = (a); const char* vb_ = (b);                      \
      vr_test_checks++;                                                  \
      if (va_ == NULL || vb_ == NULL || strcmp(va_, vb_) != 0) {         \
         vr_test_failures++;                                             \
         fprintf(stderr, "%s:%d: FAILED: %s == %s (\"%s\" != \"%s\")\n", \
                 __FILE__, __LINE__, #a, #b, va_ ? va_ : "(null)",       \
                 vb_ ? vb_ : "(null)");                                  \
      }                                                                  \
   } while (0)

// Files of the tests, in a directory of the current directory
#define TMP_DIR "tmp_coreNative"

static inline const char* tmp_path (const char* name) {
   static char path[4096];
   mkdir(TMP_DIR, 0755);
   snprintf(path, sizeof path, TMP_DIR "/%s", name);
   return path;
}

static inline void write_file (const char* path, const char* content) {
   FILE* f = fopen(path, "w");
   if (f == NULL) { perror(path); exit(2); }
   fputs(content, f);
   fclose(f);
}

static inline char* read_file (const char* path) {
   FILE* f = fopen(path, "r");
   if (f == NULL) return NULL;
   static char buf[65536];
   size_t n = fread(buf, 1, sizeof buf - 1, f);
   buf[n] = 0;
   fclose(f);
   return buf;
}

static inline int test_report (const char* name) {
   printf("%-14s %d checks, %d failed\n", name, vr_test_checks, vr_test_failures);
   return vr_test_failures == 0 ? 0 : 1;
}
