// Loads fixture.so (and the libc++_shared.so it needs) through the Intel Mac's ELF loader, with no JVM, and calls its
// self-checks. Each prints one line; the exit code is the number that failed.
#include "elfloader.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
  if (argc < 3) {
    fprintf(stderr, "usage: harness LIBDIR LIB.so [more.so ...]\n");
    return 2;
  }
  elf_set_search_dir(argv[1]);
  char err[1024] = {0};
  Module *m = NULL;
  for (int i = 2; i < argc; i++) {
    char path[1200];
    snprintf(path, sizeof path, "%s/%s", argv[1], argv[i]);
    m = elf_load(path, err, sizeof err);
    if (!m) {
      fprintf(stderr, "load %s failed: %s\n", argv[i], err);
      return 1;
    }
    fprintf(stderr, "loaded %s\n", argv[i]);
  }
  static const char *checks[] = {"fx_string_and_containers", "fx_exceptions", "fx_threads", "fx_stack_guard",
                                 "fx_stdio_and_math", "fx_clock_and_sleep", "fx_pthread_key_and_once", "fx_static_init",
                                 "fx_stat_layout", "fx_open_flags", "fx_epoll_events", "fx_uname_machine"};
  static const int want[] = {1, 3, 1, 1, 1, 1, 1, 1, 31, 15, 7, 1};
  int failed = 0;
  for (size_t i = 0; i < sizeof checks / sizeof *checks; i++) {
    int (*fn)(void) = elf_find(m, checks[i]);
    if (!fn) {
      printf("MISSING %s\n", checks[i]);
      failed++;
      continue;
    }
    fflush(stdout);
    int r = fn();
    printf("%s %s = %d\n", r == want[i] ? "ok  " : "FAIL", checks[i], r);
    fflush(stdout);
    if (r != want[i]) failed++;
  }
  return failed;
}
