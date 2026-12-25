// Loads run.sh's libraries (and what they need) through the Intel Mac's ELF loader, with no JVM, and calls its
// self-checks. Each prints one line; the exit code is the number that failed.
#include "elfloader.h"
#include <jni.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static Module *load(const char *dir, const char *name) {
  char path[1200], err[1024] = {0};
  snprintf(path, sizeof path, "%s/%s", dir, name);
  Module *m = elf_load(path, err, sizeof err);
  fprintf(stderr, m ? "loaded %s\n" : "load %s failed: %s\n", name, err);
  return m;
}

typedef struct { const char *name; int want; } Check;
static int run(Module *m, const Check *checks) {
  int failed = 0;
  for (const Check *c = checks; c->name; c++) {
    int (*fn)(void) = elf_find(m, c->name);
    if (!fn) {
      printf("MISSING %s\n", c->name);
      failed++;
      continue;
    }
    fflush(stdout);
    int r = fn();
    printf("%s %s = %d\n", r == c->want ? "ok  " : "FAIL", c->name, r);
    fflush(stdout);
    if (r != c->want) failed++;
  }
  return failed;
}

// The test app's libunwindfixture.so, whose functions are JNI's: all they ask of it is NewStringUTF.
static jstring JNICALL new_string(JNIEnv *env, const char *s) { return (jstring)strdup(s); }
static int unwinds(Module *m, const char *name, const char *want, const char *or_this) {
  struct JNINativeInterface_ table = {.NewStringUTF = new_string};
  JNIEnv env = &table;
  char symbol[128];
  snprintf(symbol, sizeof symbol, "Java_dev_apksim_composeapp_UnwindFixture_%s", name);
  jstring (*fn)(JNIEnv *, jobject) = elf_find(m, symbol);
  fflush(stdout);
  const char *seen = fn ? (const char *)fn(&env, NULL) : "no such function";
  int ok = !strcmp(seen, want) || !strcmp(seen, or_this);
  printf("%s unwind %s = %s\n", ok ? "ok  " : "FAIL", name, seen);
  fflush(stdout);
  return !ok;
}

int main(int argc, char **argv) {
  if (argc != 2) {
    fprintf(stderr, "usage: harness LIBDIR\n");
    return 2;
  }
  elf_set_search_dir(argv[1]);
  static const Check fixture[] = {{"fx_string_and_containers", 1}, {"fx_exceptions", 3}, {"fx_threads", 1}, {"fx_stack_guard", 1},
                                  {"fx_stdio_and_math", 1}, {"fx_clock_and_sleep", 1}, {"fx_pthread_key_and_once", 1},
                                  {"fx_static_init", 1}, {"fx_stat_layout", 31}, {"fx_open_flags", 15}, {"fx_epoll_events", 7},
                                  {"fx_uname_machine", 1}, {NULL, 0}};
  static const Check modern[] = {{"mod_thread_locals", 7}, {"mod_file_calls", 63}, {"mod_process_calls", 7}, {"mod_futexes", 31}, {"mod_setjmp", 7}, {"mod_folders", 7}, {NULL, 0}};
  Module *m = load(argv[1], "libc++_shared.so") ? load(argv[1], "libfixture.so") : NULL;
  int failed = m ? run(m, fixture) : 1;
  m = load(argv[1], "libmodern.so");
  failed += m ? run(m, modern) : 1;
  static const Check go[] = {{"GoAdd", 42}, {"GoRoutines", 4950}, {"GoNil", 3}, {"GoNilOften", 2000}, {"GoSignals", 1}, {"GoClock", 7}, {NULL, 0}};
  char path[1200];
  snprintf(path, sizeof path, "%s/libgofixture.so", argv[1]);
  if (!access(path, R_OK)) failed += (m = load(argv[1], "libgofixture.so")) ? run(m, go) : 1;
  m = load(argv[1], "libunwindfixture.so");  // as NativeLoaderTest expects of it
  failed += m ? unwinds(m, "exceptions", "5050 300 0 1", "5050 300 0 0") + unwinds(m, "nested", "1000 7 0", "1000 7 0") : 1;
  return failed;
}
