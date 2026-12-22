// The Intel Mac's counterparts of the pieces of the Apple Silicon loader that are specific to arm64: Linux system
// calls by x86_64 number (bionic's syscall()), and the hooks bionic.c and elfloader.c call. Android x86_64 code uses the
// System V calling convention as macOS does, so nothing is translated here; only what the kernel would answer is.
#ifndef __x86_64__
#error This file is only for x86_64
#endif
#include "elfloader.h"
#include <jni.h>
#include <errno.h>
#include <os/os_sync_wait_on_address.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>
#include <time.h>
#include <unistd.h>

int bionic_errno_to_android(int host);
enum { A_EINVAL = 22, A_ENOSYS = 38, A_EAGAIN = 11, A_ETIMEDOUT = 110 };
static long failed(void) { return -(long)bionic_errno_to_android(errno); }

extern volatile int net_offline;  // bionic_net.c

JNIEXPORT void JNICALL Java_dev_apksim_ElfLoader_nativeSetOffline(JNIEnv *env, jclass c, jboolean offline) { net_offline = offline; }

// 4 KB-aligned libraries with writable data on a 16 KB page are an Apple Silicon problem: Intel pages are 4 KB.
JNIEXPORT void JNICALL Java_dev_apksim_ElfLoader_nativeSetMoveSharedData(JNIEnv *env, jclass c, jboolean on) {
  if (on) (*env)->ThrowNew(env, (*env)->FindClass(env, "java/lang/UnsatisfiedLinkError"), "--move-shared-data is only supported on Apple Silicon");
}

void aaudio_set_enabled(int enabled);  // aaudio.c
JNIEXPORT void JNICALL Java_dev_apksim_ElfLoader_nativeSetAAudio(JNIEnv *env, jclass c, jboolean on) { aaudio_set_enabled(on); }

// An alternate signal stack for a stack overflow report is an arm64-only feature here.
void jt_alt_install(void) {}
// Go's own fault handling is not supported on Intel, so there is no handler to forward to.
void raw_handler(int sig, void *handler, const void *caller) {}

enum { FUTEX_WAIT = 0, FUTEX_WAKE = 1, FUTEX_CMD_MASK = 0x7f };
static long futex(uint32_t *addr, int op, uint32_t value, const struct timespec *timeout) {
  op &= FUTEX_CMD_MASK;
  if (op == FUTEX_WAKE) {
    if ((int)value < 1) return 0;
    return (value == 1 ? os_sync_wake_by_address_any(addr, 4, OS_SYNC_WAKE_BY_ADDRESS_NONE)
                       : os_sync_wake_by_address_all(addr, 4, OS_SYNC_WAKE_BY_ADDRESS_NONE)) == 0;
  }
  if (op != FUTEX_WAIT) return -A_ENOSYS;
  if (atomic_load((_Atomic uint32_t *)addr) != value) return -A_EAGAIN;
  if (timeout && (timeout->tv_sec < 0 || timeout->tv_nsec < 0 || timeout->tv_nsec >= 1000000000)) return -A_EINVAL;
  uint64_t ns = !timeout ? 0 : timeout->tv_sec > 1000000000 ? 1000000000000000000ull : (uint64_t)timeout->tv_sec * 1000000000ull + (uint64_t)timeout->tv_nsec;
  if (timeout && !ns) return -A_ETIMEDOUT;
  int r = timeout ? os_sync_wait_on_address_with_timeout(addr, value, 4, OS_SYNC_WAIT_ON_ADDRESS_NONE, OS_CLOCK_MACH_ABSOLUTE_TIME, ns)
                  : os_sync_wait_on_address(addr, value, 4, OS_SYNC_WAIT_ON_ADDRESS_NONE);
  return r < 0 ? failed() : 0;  // a spurious return is allowed: callers check the word again
}

// A system call by x86_64 Linux's number: the few a C++ runtime and the common libraries make through syscall().
long linux_syscall(long n, long a, long b, long c, long d, long e, long f) {
  switch (n) {
    case 39: return getpid();
    case 186: {  // gettid
      uint64_t tid = 0;
      pthread_threadid_np(NULL, &tid);
      return (long)tid;
    }
    case 202: return futex((uint32_t *)a, (int)b, (uint32_t)c, (const struct timespec *)d);
    case 318: {  // getrandom
      if (getentropy((void *)a, (size_t)b > 256 ? 256 : (size_t)b)) return failed();
      return (long)((size_t)b > 256 ? 256 : (size_t)b);
    }
    case 231:  // exit_group
      _exit((int)a & 255);
  }
  static _Atomic unsigned char said[512];
  if (n < 0 || n >= 512 || !atomic_exchange(&said[n], 1))
    fprintf(stderr, "[apksim] native code made a Linux system call nothing here implements: number %ld (x86_64's); it gets ENOSYS\n", n);
  return -A_ENOSYS;
}
