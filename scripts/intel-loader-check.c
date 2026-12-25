// Isolated check of ELF mapping and relocation, never linked into the runtime.
// libonloadgrand.so imports only these three C runtime hooks, and does not fork.
#include "elfloader.h"
#include <stdlib.h>
#include <string.h>

void crash_notes_install(void) {}
void crash_note_missing(const Module *m, const char *name) { abort(); }
void *missing_stub(const char *name) {
  fprintf(stderr, "unexpected import: %s\n", name);
  exit(2);
}

int bionic_host_has(const char *name) { return 0; }
int aaudio_enabled(void) { return 0; }
// The library draws nothing: no OpenGL ES import is the GLES library's here.
int nativegl_available(void) { return 0; }
int nativegl_binds(const char *name) { return 0; }
int nativegl_load(void) { return 0; }
const char *nativegl_problem(void) { return ""; }
void *gles_symbol(const char *name) { return NULL; }
static int no_atfork(void (*a)(void), void (*b)(void), void (*c)(void), void *d) { return -1; }
extern int __cxa_atexit(void (*)(void *), void *, void *);
extern void __cxa_finalize(void *);

void *bionic_lookup(const char *name) {
  if (!strcmp(name, "__cxa_atexit")) return __cxa_atexit;
  if (!strcmp(name, "__cxa_finalize")) return __cxa_finalize;
  if (!strcmp(name, "__register_atfork")) return no_atfork;
  return NULL;
}

int main(void) {
  char err[512] = {0};
  Module *m = elf_load("./libonloadgrand.so", err, sizeof err);
  if (!m) {
    fprintf(stderr, "%s\n", err);
    return 1;
  }
  int (*deep)(void) = elf_find(m, "onload_deep");
  int (*chain)(void) = elf_find(m, "onload_chain");
  if (!deep || !chain) return 1;
  int a = deep(), b = chain();
  printf("onload_deep=%d onload_chain=%d\n", a, b);
  return a != 13 || b != 3;
}
