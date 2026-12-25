// The Intel Mac's counterparts of the pieces of the Apple Silicon loader that are specific to arm64: Linux system
// calls by x86_64 number (bionic's syscall()), and the hooks bionic.c and elfloader.c call. Android x86_64 code uses the
// System V calling convention as macOS does, so nothing is translated here; only what the kernel would answer is.
#ifndef __x86_64__
#error This file is only for x86_64
#endif
#include "elfloader.h"
#include <jni.h>
#include <errno.h>
#include <dlfcn.h>
#include <pthread.h>
#include <setjmp.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

int bionic_errno_to_android(int host);
enum { A_EINVAL = 22, A_ENOSYS = 38 };
static long failed(void) { return -(long)bionic_errno_to_android(errno); }

extern volatile int net_offline;  // bionic_net.c

JNIEXPORT void JNICALL Java_dev_apksim_ElfLoader_nativeSetOffline(JNIEnv *env, jclass c, jboolean offline) { net_offline = offline; }

// 4 KB-aligned libraries with writable data on a 16 KB page are an Apple Silicon problem: Intel pages are 4 KB.
JNIEXPORT void JNICALL Java_dev_apksim_ElfLoader_nativeSetMoveSharedData(JNIEnv *env, jclass c, jboolean on) {
  if (on) (*env)->ThrowNew(env, (*env)->FindClass(env, "java/lang/UnsatisfiedLinkError"), "--move-shared-data is only supported on Apple Silicon");
}

void aaudio_set_enabled(int enabled);  // aaudio.c
JNIEXPORT void JNICALL Java_dev_apksim_ElfLoader_nativeSetAAudio(JNIEnv *env, jclass c, jboolean on) { aaudio_set_enabled(on); }

// An alternate signal stack for this thread, so that native code that overflows its own is reported (issue 876), as
// jnibridge.c gives one: with an unreadable page below, and freed with the thread. There each thread gets it at its first
// call into ELF code, through the trampolines. Here Java calls such code directly, so the threads that have one are those
// that load a library and those native code starts.
enum { ALT_GUARD = 16384, ALT_SIZE = 256 * 1024 };  // HotSpot writes the crash report on it
static pthread_key_t alt_key;
static pthread_once_t alt_once = PTHREAD_ONCE_INIT;
static int alt_key_ok;

static void alt_free(void *p) {
  stack_t off = {.ss_flags = SS_DISABLE};
  sigaltstack(&off, NULL);
  munmap(p, ALT_GUARD + ALT_SIZE);
}

static void alt_init(void) {
  alt_key_ok = pthread_key_create(&alt_key, alt_free) == 0;
  if (!alt_key_ok) return;
  int sigs[] = {SIGSEGV, SIGBUS};
  for (int i = 0; i < 2; i++) {
    struct sigaction sa;
    if (sigaction(sigs[i], NULL, &sa) || !(sa.sa_flags & SA_SIGINFO) || (sa.sa_flags & SA_ONSTACK)) continue;
    sa.sa_flags |= SA_ONSTACK;
    sigaction(sigs[i], &sa, NULL);
  }
}

void jt_alt_install(void) {
  pthread_once(&alt_once, alt_init);
  stack_t cur;
  if (!alt_key_ok || sigaltstack(NULL, &cur) || !(cur.ss_flags & SS_DISABLE)) return;
  char *p = mmap(NULL, ALT_GUARD + ALT_SIZE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
  if (p == MAP_FAILED) return;
  mprotect(p, ALT_GUARD, PROT_NONE);
  stack_t ss = {.ss_sp = p + ALT_GUARD, .ss_size = ALT_SIZE, .ss_flags = 0};
  if (sigaltstack(&ss, NULL) || pthread_setspecific(alt_key, p)) alt_free(p);
}

// Go's own fault handling is not supported on Intel, so there is no handler to forward to.
void raw_handler(int sig, void *handler, const void *caller) {}

// arm64's number of each system call that both kernels have, by x86_64's. From the NDK's asm/unistd_64.h of the two.
static const short arm64_number[] = {
    [0] = 63, [1] = 64, [3] = 57, [5] = 80, [8] = 62, [9] = 222, [10] = 226, [11] = 215, [13] = 134, [14] = 135,
    [16] = 29, [17] = 67, [18] = 68, [19] = 65, [20] = 66, [24] = 124, [25] = 216, [26] = 227, [27] = 232, [28] = 233,
    [32] = 23, [35] = 101, [39] = 172, [40] = 71, [41] = 198, [42] = 203, [43] = 202, [44] = 206, [45] = 207, [46] = 211,
    [47] = 212, [48] = 210, [49] = 200, [50] = 201, [51] = 204, [52] = 205, [53] = 199, [54] = 208, [55] = 209, [56] = 220,
    [62] = 129, [63] = 160, [72] = 25, [73] = 32, [74] = 82, [75] = 83, [76] = 45, [77] = 46, [79] = 17, [80] = 49,
    [81] = 50, [91] = 52, [93] = 55, [95] = 166, [96] = 169, [97] = 163, [98] = 165, [102] = 174, [104] = 176, [105] = 146,
    [106] = 144, [107] = 175, [108] = 177, [110] = 173, [113] = 145, [114] = 143, [115] = 158, [116] = 159, [117] = 147,
    [118] = 148, [119] = 149, [120] = 150, [121] = 155, [122] = 151, [123] = 152, [124] = 156, [127] = 136, [128] = 137,
    [129] = 138, [131] = 132, [137] = 43, [138] = 44, [140] = 141, [141] = 140, [149] = 228, [150] = 229, [157] = 167,
    [160] = 164, [162] = 81, [186] = 178, [188] = 5, [189] = 6, [190] = 7, [191] = 8, [192] = 9, [193] = 10, [194] = 11,
    [195] = 12, [196] = 13, [197] = 14, [198] = 15, [199] = 16, [200] = 130, [202] = 98, [203] = 122, [204] = 123,
    [217] = 61, [218] = 96, [221] = 223, [228] = 113, [229] = 114, [230] = 115, [231] = 94, [233] = 21, [234] = 131,
    [257] = 56, [258] = 34, [260] = 54, [262] = 79, [263] = 35, [264] = 38, [265] = 37, [266] = 36, [267] = 78, [268] = 53,
    [269] = 48, [271] = 73, [273] = 99, [280] = 88, [281] = 22, [285] = 47, [288] = 242, [289] = 74, [290] = 19, [291] = 20,
    [292] = 24, [293] = 59, [295] = 69, [296] = 70, [297] = 240, [299] = 243, [302] = 261, [307] = 269, [309] = 168,
    [310] = 270, [311] = 271, [316] = 276, [318] = 278, [434] = 434, [439] = 439,
};
long arm64_syscall(long n, long a, long b, long c, long d, long e, long f);  // rawsyscalls.c

// A system call by x86_64 Linux's number, for bionic's syscall().
long linux_syscall(long n, long a, long b, long c, long d, long e, long f) {
  enum { CWD = -100, NOFOLLOW = 0x100, REMOVEDIR = 0x200 };  // Linux's AT_*
  // The number is an int to the kernel. read is 0 on x86_64, and io_setup, which nothing has, on arm64.
  n = (int)n;
  if (n >= 0 && n < (long)(sizeof arm64_number / sizeof arm64_number[0]) && arm64_number[n]) return arm64_syscall(arm64_number[n], a, b, c, d, e, f);
  switch (n) {  // the older calls, which arm64 has only with a folder's descriptor or flags
    case 2: return arm64_syscall(56, CWD, a, b, c, 0, 0);                  // open
    case 4: return arm64_syscall(79, CWD, a, b, 0, 0, 0);                  // stat
    case 6: return arm64_syscall(79, CWD, a, b, NOFOLLOW, 0, 0);           // lstat
    case 21: return arm64_syscall(48, CWD, a, b, 0, 0, 0);                 // access
    case 22: return arm64_syscall(59, a, 0, 0, 0, 0, 0);                   // pipe
    case 82: return arm64_syscall(38, CWD, a, CWD, b, 0, 0);               // rename
    case 83: return arm64_syscall(34, CWD, a, b, 0, 0, 0);                 // mkdir
    case 84: return arm64_syscall(35, CWD, a, REMOVEDIR, 0, 0, 0);         // rmdir
    case 85: return arm64_syscall(56, CWD, a, 01 | 0100 | 01000, b, 0, 0);  // creat: O_WRONLY, O_CREAT, O_TRUNC
    case 86: return arm64_syscall(37, CWD, a, CWD, b, 0, 0);               // link
    case 87: return arm64_syscall(35, CWD, a, 0, 0, 0, 0);                 // unlink
    case 88: return arm64_syscall(36, a, CWD, b, 0, 0, 0);                 // symlink
    case 89: return arm64_syscall(78, CWD, a, b, c, 0, 0);                 // readlink
    case 90: return arm64_syscall(53, CWD, a, b, 0, 0, 0);                 // chmod
    case 92: return arm64_syscall(54, CWD, a, b, c, 0, 0);                 // chown
    case 94: return arm64_syscall(54, CWD, a, b, c, NOFOLLOW, 0);          // lchown
    case 111: return arm64_syscall(155, 0, 0, 0, 0, 0, 0);                 // getpgrp
    case 213: return (int)a < 1 ? -A_EINVAL : arm64_syscall(20, 0, 0, 0, 0, 0, 0);  // epoll_create
    case 232: return arm64_syscall(22, a, b, c, d, 0, 0);                  // epoll_wait
    case 284: return arm64_syscall(19, a, 0, 0, 0, 0, 0);                  // eventfd
    case 7: {  // poll
      int r = ((int (*)(void *, unsigned long, int))bionic_lookup("poll"))((void *)a, (unsigned long)b, (int)c);
      return r < 0 ? failed() : r;
    }
    case 33: {  // dup2
      int r = ((int (*)(int, int))bionic_lookup("dup2"))((int)a, (int)b);
      return r < 0 ? failed() : r;
    }
    case 201: {  // time
      time_t now = time(NULL);
      if (a) *(int64_t *)a = now;
      return now;
    }
  }
  static _Atomic unsigned char said[512];
  if (n < 0 || n >= 512 || !atomic_exchange(&said[n], 1))
    fprintf(stderr, "[apksim] native code made a Linux system call nothing here implements: number %ld (x86_64's); it gets ENOSYS\n", n);
  return -A_ENOSYS;
}

// ---------------------------------------------------------------- C++ exceptions, as linux/bionic_linux.c has them on x86_64
// Android's libc has the C++ unwinder's _Unwind_Resume, and a library built without its own (React Native's Reanimated)
// imports it: its functions call it once they have cleaned up after an exception that passes through them. The host's
// will not do, as it would call the app's libc++_shared with frames of its own kind, and libc++_shared keeps its
// unwinder to itself. But it has what throws an exception again, from where it is called: the frames above are the same, so
// the exception goes on to the handler it was on its way to.
typedef struct { void *thrown; void *rethrow; } Rethrow;  // returned in rax and rdx

// _Unwind_Exception's first field is the exception's class: LLVM's C++, whose last byte tells an exception from a
// reference to one (std::rethrow_exception's).
#define CXX_EXCEPTION 0x434C4E47432B2B00ull  // "CLNGC++\0"

// The library's own C++ runtime, as another one may be loaded for all to see.
static void *runtime_function(Module *from, const char *name) {
  void *p = elf_find_in_group(from, name);
  return p ? p : elf_find_visible(from, name);
}

__attribute__((visibility("hidden"), used)) Rethrow bionic_rethrow(uint64_t *exception, void *caller) {
  static __thread void *held;
  static __thread void (*release)(void *);
  Module *from = elf_module_for(caller);
  void *(*begin)(void *) = runtime_function(from, "__cxa_begin_catch");
  void (*end)(void) = runtime_function(from, "__cxa_end_catch");
  void *(*current)(void) = runtime_function(from, "__cxa_current_primary_exception");
  void (*drop)(void *) = runtime_function(from, "__cxa_decrement_exception_refcount");
  void *rethrow = runtime_function(from, "__cxa_rethrow_primary_exception");
  int foreign = (*exception & ~0xffull) != CXX_EXCEPTION;
  if (foreign || !begin || !end || !current || !drop || !rethrow) {
    dprintf(bionic_log_fd(), "[apksim] an exception passed through %s, which uses Android's own unwinder (_Unwind_Resume), and %s\n",
            from ? from->name : "a library",
            foreign ? "it is not one of libc++'s, the only kind apksim can go on with" : "no libc++_shared.so is loaded to go on with it");
    abort();
  }
  // Caught here, which undoes the throw's count of uncaught exceptions, and kept past the catch.
  begin(exception);
  void *thrown = current();
  end();
  if (!thrown) abort();  // the class above is one libc++ keeps, so this is not reached
  // The rethrow takes a reference of its own, so this one is over once it has. It does not return, so the next exception
  // on this thread is what lets it go: before the new one is kept, as the old one's destructor can come through here too,
  // and would let that go. What it leaves here itself goes the same way.
  while (held) {
    void *old = held;
    held = NULL;
    release(old);
  }
  held = thrown;
  release = drop;
  return (Rethrow){thrown, rethrow};
}

// Leaves no frame of its own, as an unwinder that knows only the app's libraries could not pass one.
void bionic_unwind_resume(void *exception);
__asm__(
    ".text\n"
    ".p2align 4\n"
    ".globl _bionic_unwind_resume\n"
    "_bionic_unwind_resume:\n"
    "  movq (%rsp), %rsi\n"
    "  subq $8, %rsp\n"
    "  call _bionic_rethrow\n"
    "  addq $8, %rsp\n"
    "  movq %rax, %rdi\n"
    "  jmp *%rdx\n");

// ---------------------------------------------------------------- the host's functions
// An Intel Mac's libraries have some functions twice: opendir is Mac OS X 10.4's, whose folders readdir gives with 32-bit
// inode numbers, and opendir$INODE64 is the one every program is compiled against. dlsym takes the name as it is, so
// it is asked for the newer one first. Apple Silicon has only the newer ones, by the plain names.
void *x86_host_symbol(void *lib, const char *name) {
  static const char *const newer[] = {"$INODE64", "$DARWIN_EXTSN", "$1050"};
  char full[256];
  for (int i = 0; i < 3; i++) {
    void *p = snprintf(full, sizeof full, "%s%s", name, newer[i]) < (int)sizeof full ? dlsym(lib, full) : NULL;
    if (p) return p;
  }
  return dlsym(lib, name);
}

// ---------------------------------------------------------------- symbol table
void *elf_tls_get_addr(void *index);  // elfloader.c

typedef struct { const char *name; void *fn; } Entry;
#define E(a, b) {a, (void *)b}
// What Android's x86_64 libraries import and arm64's do not, or not yet.
void *x86_lookup(const char *name) {
  static const Entry table[] = {
      E("__tls_get_addr", elf_tls_get_addr), E("_Unwind_Resume", bionic_unwind_resume),
      // Android's x86_64 jmp_buf is 88 bytes, and macOS's setjmp writes 92 (the alternate signal stack's flags last): over
      // what an image decoder keeps after it. Without the signal mask it writes 78.
      E("setjmp", _setjmp), E("_setjmp", _setjmp), E("sigsetjmp", _setjmp),
      E("longjmp", _longjmp), E("_longjmp", _longjmp), E("siglongjmp", _longjmp),
  };
  for (size_t i = 0; i < sizeof table / sizeof table[0]; i++) {
    if (!strcmp(table[i].name, name)) return table[i].fn;
  }
  return NULL;
}
