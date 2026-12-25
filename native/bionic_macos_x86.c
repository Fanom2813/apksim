// Experimental x86_64 Darwin backend. Only expose known-compatible entry points.
// No host symbol fallthrough. elfloader.c rejects missing imports before constructors.
#include "elfloader.h"
#include <jni.h>
#include <errno.h>
#include <sys/mman.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>

#if !defined(__APPLE__) || !defined(__x86_64__)
#error This file is only for Intel macOS
#endif

void *elf_tls_get_addr(void *index);
volatile int native_fallthrough;
int bionic_host_has(const char *name) { return 0; }
void *missing_stub(const char *name) { return NULL; }
void crash_notes_install(void) {}
void crash_note_missing(const Module *m, const char *name) {}

// There are no socket imports in this backend. Network requests through Java
// still use the normal app policy.
JNIEXPORT void JNICALL Java_dev_apksim_ElfLoader_nativeSetOffline(JNIEnv *env, jclass cls, jboolean offline) {}
JNIEXPORT void JNICALL Java_dev_apksim_ElfLoader_nativeSetMoveSharedData(JNIEnv *env, jclass cls, jboolean on) {
  if (on) (*env)->ThrowNew(env, (*env)->FindClass(env, "java/lang/UnsatisfiedLinkError"),
                           "--move-shared-data is only supported on Apple Silicon");
}

// No AAudio in this backend either.
int aaudio_enabled(void) { return 0; }
JNIEXPORT void JNICALL Java_dev_apksim_ElfLoader_nativeSetAAudio(JNIEnv *env, jclass cls, jboolean on) {}

// Nor native EGL (scripts/intel-jni/README.md): nativegl.c is linked for jnigraphics.c, and its functions are never found.
void *gles_symbol(const char *name) { return NULL; }
void crash_note_gles(const char *problem) {}

// ASharedMemory is not in this backend, so its folder is not used.
JNIEXPORT void JNICALL Java_dev_apksim_ElfLoader_nativeSetScratch(JNIEnv *env, jclass cls, jstring scratch) {}

// No library can import __android_log_*, so there is never a line. AdbLog's thread asks again at once when await
// returns, so it does not.
JNIEXPORT jbyteArray JNICALL Java_dev_apksim_ElfLoader_nativeTakeLog(JNIEnv *env, jclass cls) { return NULL; }
JNIEXPORT void JNICALL Java_dev_apksim_ElfLoader_nativeAwaitLog(JNIEnv *env, jclass cls) {
  for (;;) pause();
}

extern int __cxa_atexit(void (*)(void *), void *, void *);
extern void __cxa_finalize(void *);
static int unsupported_atfork(void (*a)(void), void (*b)(void), void (*c)(void), void *d) {
  return 12;  // ENOMEM, the registration failed. No guest callbacks on host forks.
}

// Only the default thread attributes are ABI-independent. Never interpret an
// Android pthread_attr_t as Darwin's opaque structure.
static int start_thread(pthread_t *thread, const void *attrs, void *(*start)(void *), void *arg) {
  if (attrs) return 22;  // EINVAL
  return pthread_create(thread, NULL, start, arg);
}

// Libraries come through Java here, one by one, each checked. Native code that asks for one itself gets none.
static void *no_dlopen(const char *path, int flags) { return NULL; }

static int property_get(const char *key, char *value) {
  if (!value) return 0;
  // The framework in this build is API 37 (Host.java).
  if (key && !strcmp(key, "ro.build.version.sdk")) {
    memcpy(value, "37", 3);
    return 2;
  }
  value[0] = 0;
  return 0;
}

// DataStore passes MAP_SHARED with optional Linux MAP_POPULATE (a prefault
// hint). Never forward Linux flags directly to Darwin.
static void *map_shared(void *addr, size_t len, int prot, int flags, int fd, off_t offset) {
  if (addr || fd < 0 || (flags != 1 && flags != 0x8001) || (prot & ~3)) {
    errno = EINVAL;
    return MAP_FAILED;
  }
  return mmap(NULL, len, prot, MAP_SHARED, fd, offset);
}

static int *counter_errno(void) { return &errno; }

// The counter passes errno directly to strerror. Scope these host values
// and the file operations to that reviewed library.
void *counter_lookup(const char *name) {
  if (!strcmp(name, "mmap")) return map_shared;
  if (!strcmp(name, "ftruncate")) return ftruncate;
  if (!strcmp(name, "__errno")) return counter_errno;
  if (!strcmp(name, "strerror")) return strerror;
  return NULL;
}

void *bionic_lookup(const char *name) {
  if (!strcmp(name, "__system_property_get")) return property_get;
  if (!strcmp(name, "dlopen")) return no_dlopen;
  if (!strcmp(name, "pthread_create")) return start_thread;
  if (!strcmp(name, "pthread_join")) return pthread_join;
  if (!strcmp(name, "__register_atfork")) return unsupported_atfork;
  if (!strcmp(name, "__tls_get_addr")) return elf_tls_get_addr;
#define SAME(fn) if (!strcmp(name, #fn)) return (void *)fn
  SAME(__cxa_atexit);
  SAME(__cxa_finalize);
  SAME(memcpy);
  SAME(memmove);
  SAME(memset);
  SAME(memcmp);
  SAME(strlen);
  SAME(strcmp);
  SAME(atoi);
  SAME(strncmp);
  SAME(malloc);
  SAME(calloc);
  SAME(realloc);
  SAME(free);
#undef SAME
  void *fn = jnigraphics_lookup(name);
  if (!fn) fn = assets_lookup(name);
  if (!fn) fn = alooper_lookup(name);
  if (!fn) fn = atrace_lookup(name);
  return fn;
}
