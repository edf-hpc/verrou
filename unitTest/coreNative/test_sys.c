/* Native implementation of the system services (vr_sys_native.c): same
   semantics as the Valgrind services they replace */

#include "test_common.h"
#include "vr_expand.h"

static void test_string_match (void) {
   CHECK(VR_(string_match)("abc", "abc"));
   CHECK(!VR_(string_match)("abc", "abcd"));
   CHECK(!VR_(string_match)("abcd", "abc"));
   CHECK(VR_(string_match)("", ""));
   CHECK(!VR_(string_match)("", "a"));
   CHECK(VR_(string_match)("*", ""));
   CHECK(VR_(string_match)("*", "anything"));
   CHECK(VR_(string_match)("a*", "a"));
   CHECK(VR_(string_match)("a*c", "abbbc"));
   CHECK(!VR_(string_match)("a*c", "abbbd"));
   CHECK(VR_(string_match)("*.so*", "/usr/lib/libm.so.6"));
   CHECK(VR_(string_match)("*libm-*.so*", "/lib/libm-2.31.so"));
   CHECK(!VR_(string_match)("*libm.so*", "/lib/libmvec.so.1"));
   CHECK(VR_(string_match)("?", "x"));
   CHECK(!VR_(string_match)("?", ""));
   CHECK(!VR_(string_match)("?", "xy"));
   CHECK(VR_(string_match)("a?c", "abc"));
   CHECK(VR_(string_match)("**a**", "bab"));
   CHECK(VR_(string_match)("*a*b", "xaxxbab"));       // backtracking
   CHECK(!VR_(string_match)("*a*b", "xaxxba"));
   CHECK(VR_(string_match)("_Z*Foo*", "_ZN3FooC2Ev"));
}

static void test_strto (void) {
   HChar* end;
   const HChar* s = "  +123abc";
   CHECK(VR_(strtoull10)(s, &end) == 123);
   CHECK(end == s + 6);
   s = "xyz";
   CHECK(VR_(strtoull10)(s, &end) == 0);
   CHECK(end == s);                       // nothing converted
   CHECK(VR_(strtoll10)(" -42 ", &end) == -42);
   CHECK(*end == ' ');
   CHECK(VR_(strtoull10)("0x10", NULL) == 0); // decimal only
   CHECK(VR_(strtoull10)("18446744073709551615", NULL) == 18446744073709551615ULL);
}

// read all the lines given by VR_(get_line), separated by |
static const char* get_all_lines (const char* content, int* lineno) {
   static char res[4096];
   const char* path = tmp_path("lines.txt");
   write_file(path, content);
   Int fd = VR_(fd_open)(path, VR_O_RDONLY, 0);
   CHECK(fd >= 0);
   SizeT nLine = 4; // small: the buffer must grow
   HChar* line = VR_(malloc)("test.lines", nLine);
   res[0] = 0;
   *lineno = 0;
   while (!VR_(get_line)(fd, &line, &nLine, lineno)) {
      strcat(res, line);
      strcat(res, "|");
   }
   VR_(free)(line);
   VR_(close)(fd);
   return res;
}

static void test_get_line (void) {
   int lineno;
   CHECK_STR(get_all_lines("a b\n\n  c\t \n# comment\nd\n", &lineno), "a b|c|d|");
   CHECK(lineno == 5);
   CHECK_STR(get_all_lines("", &lineno), "");
   CHECK_STR(get_all_lines("\n\n   \n", &lineno), "");
   // last line without \n: returned as read, not trimmed
   CHECK_STR(get_all_lines("a\nlast  ", &lineno), "a|last  |");
   // last line without \n: even a comment is returned (workaround in the
   // readers of verrou)
   CHECK_STR(get_all_lines("a\n#last", &lineno), "a|#last|");
   // a location line of a suppression stops the reading, as in Valgrind:
   // the file must be read to the end before another one (shared buffer)
   CHECK_STR(get_all_lines("a\nfun:f\nb\n", &lineno), "a|");
   get_all_lines("", &lineno); // empties the shared buffer
   // long line
   char longLine[3000];
   memset(longLine, 'x', sizeof longLine - 2);
   longLine[sizeof longLine - 2] = '\n';
   longLine[sizeof longLine - 1] = 0;
   const char* res = get_all_lines(longLine, &lineno);
   CHECK(strlen(res) == sizeof longLine - 2 + 1);
}

// the expansion of format exits with code 1 and a message containing expected
static Bool expand_error (const char* format, const char* expected) {
   int fds[2];
   if (pipe(fds) != 0) return False;
   fflush(stdout);
   fflush(stderr);
   pid_t pid = fork();
   if (pid == 0) {
      dup2(fds[1], 2);
      close(fds[0]);
      vr_expand_file_name("--opt", format);
      _exit(0); // not reached on error
   }
   close(fds[1]);
   char buf[1024];
   ssize_t n, total = 0;
   while ((n = read(fds[0], buf + total, sizeof buf - 1 - total)) > 0) total += n;
   buf[total] = 0;
   close(fds[0]);
   int status;
   waitpid(pid, &status, 0);
   Bool ok = WIFEXITED(status) && WEXITSTATUS(status) == 1 && strstr(buf, expected) != NULL;
   if (!ok) fprintf(stderr, "expand_error(%s): status %d, message: %s\n", format, status, buf);
   return ok;
}

static void test_expand_file_name (void) {
   char expected[8192];
   char cwd[4096];
   CHECK(getcwd(cwd, sizeof cwd) != NULL);

   HChar* r = vr_expand_file_name("opt", "/abs/name");
   CHECK_STR(r, "/abs/name");
   VR_(free)(r);

   r = vr_expand_file_name("opt", "rel/name");
   snprintf(expected, sizeof expected, "%s/rel/name", cwd);
   CHECK_STR(r, expected);
   VR_(free)(r);

   r = vr_expand_file_name("opt", "/a/%p.%%");
   snprintf(expected, sizeof expected, "/a/%d.%%", (int)getpid());
   CHECK_STR(r, expected);
   VR_(free)(r);

   setenv("VR_TEST_VAR", "a_rather_long_value_to_grow_the_buffer", 1);
   r = vr_expand_file_name("opt", "/x/%q{VR_TEST_VAR}/y");
   CHECK_STR(r, "/x/a_rather_long_value_to_grow_the_buffer/y");
   VR_(free)(r);

   r = vr_expand_file_name("opt", "/n%n");
   HChar* r2 = vr_expand_file_name("opt", "/n%n.%n");
   CHECK_STR(r, "/n1");
   CHECK_STR(r2, "/n2.3");
   VR_(free)(r);
   VR_(free)(r2);

   // a relative name made absolute by %q{VAR} is not prefixed
   setenv("VR_TEST_ABS", "/abs", 1);
   r = vr_expand_file_name("opt", "%q{VR_TEST_ABS}/f");
   CHECK_STR(r, "/abs/f");
   VR_(free)(r);

   // errors of the user: message with the option, exit code 1
   unsetenv("VR_TEST_UNSET");
   CHECK(expand_error("/a/%q{VR_TEST_UNSET}", "--opt=/a/%q{VR_TEST_UNSET}: environment variable 'VR_TEST_UNSET' is not set"));
   CHECK(expand_error("/a/%q{VR_TEST", "--opt=/a/%q{VR_TEST: missing '}' in %q specifier"));
   CHECK(expand_error("/a/%qVAR", "--opt=/a/%qVAR: expected '{' after '%q'"));
   CHECK(expand_error("/a/%x", "--opt=/a/%x: expected 'p', 'n', 'q' or '%' after '%'"));
   CHECK(expand_error("/a/%", "--opt=/a/%: expected 'p', 'n', 'q' or '%' after '%'"));
   CHECK(expand_error("~/a", "--opt=~/a: file name beginning with '~'"));
   CHECK(expand_error("", "--opt=: no file name given"));
}

static void test_files (void) {
   const char* path = tmp_path("fopen.txt");
   VR_File* f = VR_(fopen)(path, VR_O_CREAT|VR_O_TRUNC|VR_O_WRONLY, VR_S_IRUSR|VR_S_IWUSR);
   CHECK(f != NULL);
   VR_(fprintf)(f, "%s\t%d\n", "fn", 12);
   VR_(fclose)(f);
   CHECK_STR(read_file(path), "fn\t12\n");
   CHECK(VR_(fopen)(tmp_path("missing/dir/file"), VR_O_RDONLY, 0) == NULL);
   CHECK(VR_(fd_open)(tmp_path("missing/dir/file"), VR_O_RDONLY, 0) == -1);

   Int fds[2];
   CHECK(VR_(pipe)(fds) == 0);
   CHECK(VR_(dup2)(fds[1], 100) == 100);
   CHECK(VR_(dup2)(-5, 101) == -1);
   CHECK(VR_(write)(100, "x", 1) == 1);
   char c = 0;
   CHECK(VR_(read)(fds[0], &c, 1) == 1 && c == 'x');
   VR_(close)(100);
   VR_(close)(fds[0]);
   VR_(close)(fds[1]);

   // directories: VR_(is_dir) and vr_make_dir (mkdir -p, name with a space)
   CHECK(VR_(is_dir)(TMP_DIR));
   CHECK(!VR_(is_dir)(path));
   CHECK(!VR_(is_dir)(TMP_DIR "/missing"));
   CHECK(system("rm -rf '" TMP_DIR "/new dir'") == 0);
   vr_make_dir("--opt", TMP_DIR "/new dir/sub");
   CHECK(VR_(is_dir)(TMP_DIR "/new dir/sub"));
   vr_make_dir("--opt", TMP_DIR "/new dir/sub"); // already there: nothing
   CHECK(VR_(is_dir)(TMP_DIR "/new dir/sub"));
}

static void test_memory (void) {
   HChar* s = VR_(strdup)("test", "abc");
   CHECK_STR(s, "abc");
   VR_(free)(s);
   CHECK(VR_(strdup)("test", NULL) == NULL);
   Int* t = VR_(calloc)("test", 10, sizeof(Int));
   Int sum = 0;
   for (int i = 0; i < 10; i++) sum += t[i];
   CHECK(sum == 0);
   VR_(free)(t);
}

int main (void) {
   test_string_match();
   test_strto();
   test_get_line();
   test_expand_file_name();
   test_files();
   test_memory();
   return test_report("test_sys");
}
