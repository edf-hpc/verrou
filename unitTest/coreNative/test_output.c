/* Output files and fork (vr_output.c), with real forks: the child calls
   vr_output_fork_child as the frontend does after a fork of the
   application */

#include "test_common.h"
#include "vr_output.h"

static char* read_path (const char* format, int pid) {
   char name[4096];
   snprintf(name, sizeof name, format, pid);
   return read_file(name);
}

static void expect (const char* format, int pid, const char* expected) {
   char name[4096];
   snprintf(name, sizeof name, format, pid);
   const char* content = read_file(name);
   CHECK_STR(content, expected);
   if (content == NULL || strcmp(content, expected) != 0)
      fprintf(stderr, "   file %s\n", name);
}

static int wait_child (pid_t pid) {
   int status = 0;
   waitpid(pid, &status, 0);
   return WIFEXITED(status) ? WEXITSTATUS(status) : 99;
}

static pid_t do_fork (void) {
   vr_output_fork_pre();
   fflush(stdout);
   fflush(stderr);
   pid_t pid = fork();
   if (pid == 0)
      vr_output_fork_child();
   return pid;
}

// child and grandchild: EMPTY restarts empty, COPY starts with the parent
static void test_fork (void) {
   CHECK(system("rm -rf " TMP_DIR "/fork && mkdir -p " TMP_DIR "/fork") == 0);
   int parent = getpid();
   Vr_Output* empty = vr_output_open("--empty", TMP_DIR "/fork/empty-%p", True, VR_OUTPUT_FORK_EMPTY);
   Vr_Output* copy = vr_output_open("--copy", TMP_DIR "/fork/copy-%p", True, VR_OUTPUT_FORK_COPY);
   vr_output_printf(empty, "p1\n");
   vr_output_printf(copy, "p1\n"); // in the buffer at the fork

   pid_t child = do_fork();
   if (child == 0) {
      vr_output_printf(empty, "c1\n");
      vr_output_printf(copy, "c1\n");        // in memory: file not created
      pid_t gchild = do_fork();
      if (gchild == 0) {
         vr_output_printf(copy, "g1\n");
         vr_output_close(empty);             // created empty at the end
         vr_output_close(copy);
         _exit(0);
      }
      int st = wait_child(gchild);
      vr_output_printf(copy, "c2\n");
      vr_output_close(empty);
      vr_output_close(copy);
      _exit(st);
   }
   CHECK(wait_child(child) == 0);
   vr_output_printf(empty, "p2\n");
   vr_output_printf(copy, "p2\n");
   vr_output_close(empty);
   vr_output_close(copy);

   expect(TMP_DIR "/fork/empty-%d", parent, "p1\np2\n");
   expect(TMP_DIR "/fork/copy-%d", parent, "p1\np2\n");
   expect(TMP_DIR "/fork/empty-%d", child, "c1\n");
   expect(TMP_DIR "/fork/copy-%d", child, "p1\nc1\nc2\n");
   // the grandchild: the only other files
   FILE* ls = popen("ls " TMP_DIR "/fork | sort | tr '\\n' ' '", "r");
   char list[4096] = "";
   if (fgets(list, sizeof list, ls) == NULL) list[0] = 0;
   pclose(ls);
   int n = 0;
   for (char* p = list; *p; p++) n += (*p == ' ');
   CHECK(n == 6);
   char cmd[4096];
   snprintf(cmd, sizeof cmd, "cat $(ls " TMP_DIR "/fork/copy-* | grep -v -e '-%d$' -e '-%d$')", parent, (int)child);
   FILE* g = popen(cmd, "r");
   char gcontent[4096] = "";
   size_t len = fread(gcontent, 1, sizeof gcontent - 1, g);
   gcontent[len] = 0;
   pclose(g);
   CHECK_STR(gcontent, "p1\nc1\ng1\n"); // parent at the fork + child before its fork
}

// a child which ends without closing (exec): files only for the EMPTY written
// by the child
static void test_exec (void) {
   CHECK(system("rm -rf " TMP_DIR "/exec && mkdir -p " TMP_DIR "/exec") == 0);
   Vr_Output* empty = vr_output_open("--empty", TMP_DIR "/exec/empty-%p", True, VR_OUTPUT_FORK_EMPTY);
   Vr_Output* empty2 = vr_output_open("--empty2", TMP_DIR "/exec/empty2-%p", True, VR_OUTPUT_FORK_EMPTY);
   Vr_Output* copy = vr_output_open("--copy", TMP_DIR "/exec/copy-%p", True, VR_OUTPUT_FORK_COPY);
   vr_output_printf(copy, "p1\n");
   pid_t child = do_fork();
   if (child == 0) {
      vr_output_printf(copy, "c1\n");
      vr_output_printf(empty2, "c1\n");
      _exit(0); // no vr_output_close
   }
   wait_child(child);
   vr_output_close(empty);
   vr_output_close(empty2);
   vr_output_close(copy);
   CHECK(read_path(TMP_DIR "/exec/copy-%d", child) == NULL);
   CHECK(read_path(TMP_DIR "/exec/empty-%d", child) == NULL);
   // created at the first write (the buffer is lost by exec, as with a VgFile)
   expect(TMP_DIR "/exec/empty2-%d", child, "");
}

// name without %p: the child does not write in the file of the parent
static void test_same_name (void) {
   CHECK(system("rm -rf " TMP_DIR "/same && mkdir -p " TMP_DIR "/same") == 0);
   Vr_Output* out = vr_output_open("--same", TMP_DIR "/same/out", False, VR_OUTPUT_FORK_EMPTY);
   Vr_Output* copy = vr_output_open("--same-copy", TMP_DIR "/same/copy", False, VR_OUTPUT_FORK_COPY);
   // registered until the end of the process, as the options of verrou
   static HChar* end = NULL;
   static HChar* endPid = NULL;
   vr_output_end_file_name(&end, "--end", TMP_DIR "/same/end");
   vr_output_end_file_name(&endPid, "--end-pid", TMP_DIR "/same/end-%p");
   HChar* endParent = strdup(end);
   HChar* endPidParent = strdup(endPid);
   vr_output_printf(out, "p1\n");
   vr_output_printf(copy, "p1\n");
   pid_t child = do_fork();
   if (child == 0) {
      // stderr of the child: the warnings
      if (freopen(TMP_DIR "/same/stderr", "w", stderr) == NULL) _exit(3);
      vr_output_printf(out, "c1\n");
      vr_output_printf(copy, "c1\n");
      vr_output_close(out);
      vr_output_close(copy);
      int ok = strcmp(end, "/dev/null") == 0 && strcmp(endPid, endPidParent) != 0;
      vr_output_fini();
      fflush(stderr);
      _exit(ok ? 0 : 4);
   }
   CHECK(wait_child(child) == 0);
   vr_output_printf(out, "p2\n");
   vr_output_close(out);
   vr_output_close(copy);
   CHECK_STR(read_file(TMP_DIR "/same/out"), "p1\np2\n");
   CHECK_STR(read_file(TMP_DIR "/same/copy"), "p1\n");
   const char* err = read_file(TMP_DIR "/same/stderr");
   CHECK(err != NULL && strstr(err, "Warning: --same=" TMP_DIR "/same/out: the name does not depend on the pid") != NULL);
   CHECK(err != NULL && strstr(err, "Warning: --same-copy=") != NULL);
   CHECK(err != NULL && strstr(err, "Warning: --end=" TMP_DIR "/same/end: the name does not depend on the pid") != NULL);
   CHECK(err != NULL && strstr(err, "--end-pid") == NULL);
   CHECK_STR(end, endParent);
   free(endParent); free(endPidParent);
}

// exit before the end (VR_(exit), VR_(user_error)): the buffers are written,
// but not by the child of VR_(fork) (no fork hook, as the IOMatch filter)
static void test_exit (void) {
   CHECK(system("rm -rf " TMP_DIR "/exit && mkdir -p " TMP_DIR "/exit") == 0);
   Vr_Output* empty = vr_output_open("--empty", TMP_DIR "/exit/empty-%p", True, VR_OUTPUT_FORK_EMPTY);
   Vr_Output* copy = vr_output_open("--copy", TMP_DIR "/exit/copy-%p", True, VR_OUTPUT_FORK_COPY);
   vr_output_printf(empty, "p1\n");
   vr_output_printf(copy, "p1\n");

   fflush(stdout);
   fflush(stderr);
   pid_t raw = VR_(fork)();
   if (raw == 0) {
      VR_(exit)(0);
   }
   CHECK(wait_child(raw) == 0);

   pid_t child = do_fork();
   if (child == 0) {
      vr_output_printf(empty, "c1\n");
      vr_output_printf(copy, "c1\n");       // in memory: file not created
      VR_(user_error)("test of the exit");
   }
   CHECK(wait_child(child) == 1);
   expect(TMP_DIR "/exit/empty-%d", child, "c1\n");
   expect(TMP_DIR "/exit/copy-%d", child, "p1\nc1\n");

   vr_output_printf(empty, "p2\n");
   vr_output_close(empty);
   vr_output_close(copy);
   expect(TMP_DIR "/exit/empty-%d", getpid(), "p1\np2\n");
   expect(TMP_DIR "/exit/copy-%d", getpid(), "p1\n");
}

// file in a directory created if needed (mkdir -p, name with a space), or
// in the current directory
static void test_in_dir (void) {
   CHECK(system("rm -rf '" TMP_DIR "/in dir'") == 0);
   Vr_Output* out = vr_output_open_in_dir("--rep", TMP_DIR "/in dir/sub", "f-%p", True, VR_OUTPUT_FORK_EMPTY);
   vr_output_printf(out, "a\n");
   vr_output_close(out);
   expect(TMP_DIR "/in dir/sub/f-%d", getpid(), "a\n");
   Vr_Output* again = vr_output_open_in_dir("--rep", TMP_DIR "/in dir/sub", "g", True, VR_OUTPUT_FORK_EMPTY);
   vr_output_close(again); // directory already there
   CHECK(read_file(TMP_DIR "/in dir/sub/g") != NULL);
   Vr_Output* cur = vr_output_open_in_dir("--rep", NULL, TMP_DIR "/cur-%p", False, VR_OUTPUT_FORK_EMPTY);
   vr_output_printf(cur, "b\n");
   vr_output_close(cur);
   expect(TMP_DIR "/cur-%d", getpid(), "b\n");
}

// long lines (vr_output_printf beyond its local buffer), buffer of 8 KiB
static void test_long (void) {
   char* big = malloc(20001);
   for (int i = 0; i < 20000; i++) big[i] = (char)('a' + i % 26);
   big[20000] = 0;
   Vr_Output* out = vr_output_open("--long", TMP_DIR "/long", False, VR_OUTPUT_FORK_EMPTY);
   for (int i = 0; i < 3; i++)
      vr_output_printf(out, "%d:%s\n", i, big);
   vr_output_close(out);
   const char* content = read_file(TMP_DIR "/long");
   CHECK(content != NULL && strlen(content) == 3 * (20000 + 3));
   CHECK(content != NULL && strncmp(content + 20003 + 2, big, 20000) == 0);
   free(big);
}

int main (void) {
   tmp_path("");
   test_fork();
   test_exec();
   test_same_name();
   test_exit();
   test_in_dir();
   test_long();
   return test_report("test_output");
}
