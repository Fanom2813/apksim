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
#include <fenv.h>
#include <pthread.h>
#include <setjmp.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/ucontext.h>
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

// Code that asks Linux's kernel itself, with a `syscall` instruction (Go's and Rust's runtimes, some protectors). An
// Intel Mac's kernel has no call by such a number (its own have a class in the top byte) and answers with SIGSYS, the
// registers as they were and the next instruction to go on with: so the call is answered there, about 5 us each. On
// Apple Silicon, whose kernel would take the number for one of its own, rawsyscalls.c rewrites the instructions instead.
static struct sigaction before_sys;
static __thread Module *sys_caller;  // whose call is being answered
static void on_sys(int sig, siginfo_t *info, void *context) {
  int kept = errno;
  _STRUCT_X86_THREAD_STATE64 *r = &((ucontext_t *)context)->uc_mcontext->__ss;
  Module *m = elf_module_for((void *)(r->__rip - 2));
  if (!m) {  // not an Android library's: as without this
    sigaction(SIGSYS, &before_sys, NULL);
    raise(SIGSYS);
    return;
  }
  Module *outer = sys_caller;
  sys_caller = m;
  r->__rax = (uint64_t)linux_syscall((long)r->__rax, (long)r->__rdi, (long)r->__rsi, (long)r->__rdx, (long)r->__r10, (long)r->__r8, (long)r->__r9);
  sys_caller = outer;
  r->__rflags &= ~1ull;  // macOS's sign of a failure
  errno = kept;
}

static void answer_raw_calls(void) {
  // Not deferred: a call can wait for long, and another signal's handler can make one.
  struct sigaction sa = {.sa_sigaction = on_sys, .sa_flags = SA_SIGINFO | SA_NODEFER | SA_ONSTACK | SA_RESTART};
  sigaction(SIGSYS, &sa, &before_sys);
}

// Linux's vDSO: the library the kernel maps into every process, in which Go's runtime finds clock_gettime and
// gettimeofday (AT_SYSINFO_EHDR in /proc/self/auxv; runtime/vdso_linux.go), so that reading the time is a call. Without
// one each reading is a system call, a signal here: two thirds of those of an app in Go that shows a blinking cursor.
// This is as much of an ELF image as such a reader looks at. The symbols' values are distances to the functions below.
// There is no __vdso_getrandom, whose callers keep a state the kernel lays out: they make the system call.
static int (*clock_now)(int, struct timespec *);  // bionic.c's, looked up once (vdso_make)
static int (*day_now)(void *, void *);
static long vdso_clock_gettime(int id, struct timespec *t) {
  int kept = errno;
  long r = clock_now(id, t) ? failed() : 0;
  errno = kept;
  return r;
}
static long vdso_gettimeofday(void *t, void *zone) {
  int kept = errno;
  long r = day_now(t, zone) ? failed() : 0;
  errno = kept;
  return r;
}
enum { VDSO_SYMBOLS = 3 };  // the empty one first
static struct {
  struct { uint8_t ident[16]; uint16_t type, machine; uint32_t version; uint64_t entry, phoff, shoff; uint32_t flags; uint16_t ehsize, phentsize, phnum, shentsize, shnum, shstrndx; } head;
  struct { uint32_t type, flags; uint64_t offset, vaddr, paddr, filesz, memsz, align; } segments[2];
  struct { int64_t tag; uint64_t value; } dynamic[9];
  struct { uint32_t name; uint8_t info, other; uint16_t section; uint64_t value, size; } symbols[VDSO_SYMBOLS];
  struct { uint16_t version, flags, index, count; uint32_t hash, aux, next; uint32_t name, name_next; } defined;
  uint32_t hash[2 + 1 + VDSO_SYMBOLS];  // one bucket, and the chain through every symbol
  uint16_t versions[VDSO_SYMBOLS];
  char names[64];
} vdso;
static void vdso_make(void) {
  *(void **)&clock_now = bionic_lookup("clock_gettime"), *(void **)&day_now = bionic_lookup("gettimeofday");
#define AT(field) ((uint64_t)((uint8_t *)&vdso.field - (uint8_t *)&vdso))
  static const char names[] = "\0__vdso_clock_gettime\0__vdso_gettimeofday\0LINUX_2.6";
  _Static_assert(sizeof names <= sizeof vdso.names, "the vDSO's names");
  enum { CLOCK = 1, DAY = CLOCK + sizeof "__vdso_clock_gettime", VERSION = DAY + sizeof "__vdso_gettimeofday" };
  memcpy(vdso.names, names, sizeof names);
  memcpy(vdso.head.ident, "\177ELF\2\1\1", 7);
  vdso.head.type = 3, vdso.head.machine = 62, vdso.head.version = 1;  // ET_DYN, EM_X86_64
  vdso.head.phoff = AT(segments), vdso.head.ehsize = sizeof vdso.head, vdso.head.phentsize = sizeof vdso.segments[0], vdso.head.phnum = 2;
  vdso.segments[0].type = 1, vdso.segments[0].flags = 4;  // PT_LOAD, all of it
  vdso.segments[0].filesz = vdso.segments[0].memsz = sizeof vdso, vdso.segments[0].align = 8;
  vdso.segments[1].type = 2, vdso.segments[1].flags = 4;  // PT_DYNAMIC
  vdso.segments[1].offset = vdso.segments[1].vaddr = vdso.segments[1].paddr = AT(dynamic);
  vdso.segments[1].filesz = vdso.segments[1].memsz = sizeof vdso.dynamic, vdso.segments[1].align = 8;
  const uint64_t dynamic[][2] = {{4 /* DT_HASH */, AT(hash)}, {5 /* DT_STRTAB */, AT(names)}, {6 /* DT_SYMTAB */, AT(symbols)},
                                 {10 /* DT_STRSZ */, sizeof names}, {11 /* DT_SYMENT */, sizeof vdso.symbols[0]}, {0x6ffffff0 /* DT_VERSYM */, AT(versions)},
                                 {0x6ffffffc /* DT_VERDEF */, AT(defined)}, {0x6ffffffd /* DT_VERDEFNUM */, 1}, {0, 0}};
  _Static_assert(sizeof dynamic == sizeof vdso.dynamic, "the vDSO's dynamic table");
  memcpy(vdso.dynamic, dynamic, sizeof dynamic);
  void *const functions[VDSO_SYMBOLS] = {NULL, (void *)vdso_clock_gettime, (void *)vdso_gettimeofday};
  const uint32_t name[VDSO_SYMBOLS] = {0, CLOCK, DAY};
  for (int i = 1; i < VDSO_SYMBOLS; i++) {
    vdso.symbols[i].name = name[i], vdso.symbols[i].info = 1 << 4 | 2, vdso.symbols[i].section = 1;  // STB_GLOBAL, STT_FUNC
    vdso.symbols[i].value = (uint64_t)functions[i] - (uint64_t)&vdso;
    vdso.versions[i] = 2;
  }
  vdso.defined.version = 1, vdso.defined.index = 2, vdso.defined.count = 1, vdso.defined.hash = 0x3ae75f6;  // ELF's hash of LINUX_2.6
  vdso.defined.aux = 20, vdso.defined.name = VERSION;
  vdso.hash[0] = 1, vdso.hash[1] = VDSO_SYMBOLS;
  vdso.hash[2] = 1;  // the bucket: symbol 1, then 2, then the end
  vdso.hash[3 + 1] = 2;
#undef AT
}
const void *bionic_vdso(void) {
  static pthread_once_t once = PTHREAD_ONCE_INIT;
  pthread_once(&once, vdso_make);
  return &vdso;
}

// An alternate signal stack for this thread, so that native code that overflows its own is reported (issue 876), as
// jnibridge.c gives one: with an unreadable page below, and freed with the thread. There each thread gets it at its first
// call into ELF code, through the trampolines. Here Java calls such code directly, so a thread gets it as it loads a
// library or starts, Java's once the first library is loaded (jnibridge_linux.c) and native code's always.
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
  answer_raw_calls();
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

// A handler for SIGSEGV or SIGBUS, which on_go_fault below calls for a fault in the Go library that sets it.
// caller: the code that asks; in apksim's own library for a system call.
void raw_handler(int sig, void *handler, const void *caller) {
  Module *m = elf_module_for(caller);
  if (!m) m = sys_caller;
  if (!m || !elf_find(m, "x_cgo_inittls")) return;
  atomic_store(sig == 7 ? &m->on_bus : &m->on_segv, (uintptr_t)handler > 1 ? handler : NULL);  // not SIG_DFL or SIG_IGN
}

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

// ---------------------------------------------------------------- Go's runtime
// Go keeps each thread's goroutine in a word of the thread's own block, which it reads through %fs, Linux's thread
// register, at nearly every function's start. macOS leaves FS at zero and has its threads' blocks in GS: a pthread key's
// value is at %gs:(key * 8). So a Go library is made to look for a key's value, as it did before Android 10 (told that
// Android 10's mark is missing, linux/bionic_linux.c "Go's runtime"), and its %fs reads become %gs reads: the word it finds
// is that key's. That is one byte of an instruction. Bytes that look like one are in other instructions too, so each is
// changed when it first runs: with FS at zero it faults, at an address below 4 GB, where nothing is ever mapped.
// Any other fault in Go's code, a nil pointer above all, goes to Go's own handler, which makes it a panic that code recovers
// from (rawsyscalls.c "faults in such a library" is arm64's): with x86_64 Linux's siginfo and context, on Go's signal stack.
enum { GO_KEYS = 4, GO_BLOCK = 768 * 8 };  // macOS has 768 keys, an app's from 256 on; Go looks through the first 384 words
static pthread_key_t go_keys[GO_KEYS];
static _Atomic int go_keys_left;
static struct sigaction before_go[2];

// Kept until a Go library asks, as others could take all the low ones by then.
__attribute__((constructor)) static void keep_go_keys(void) {
  for (int n = 0; n < GO_KEYS && !pthread_key_create(&go_keys[n], NULL); n++) go_keys_left = n + 1;
}

// `64 REX op modrm`: a move or comparison between a register and %fs:(register), with a displacement or none. Not one
// at a fixed address, %fs:0 above all, which other code reads for the thread's block itself.
static int reads_fs(const uint8_t *p) {
  if (p[0] != 0x64 || (p[1] & 0xf0) != 0x40) return 0;
  int mod = p[3] >> 6, rm = p[3] & 7;
  if (mod == 3 || (mod == 0 && (rm == 5 || (rm == 4 && (p[4] & 7) == 5)))) return 0;
  return p[2] == 0x8b || p[2] == 0x89 || p[2] == 0x3b || p[2] == 0x39 || p[2] == 0xc7;
}

typedef struct { int signo, error, code, pad; void *addr; uint64_t rest[13]; } ASiginfo;
typedef struct {
  uint64_t flags, link;
  struct { void *sp; int flags; size_t size; } stack;
  uint64_t r8, r9, r10, r11, r12, r13, r14, r15, rdi, rsi, rbp, rbx, rdx, rax, rcx, rsp, rip, rflags;
  uint64_t segments, error, trap, old_mask, address;  // segments: cs, gs, fs and ss, 16 bits each
  void *fp;  // the floating-point state: none
  uint64_t reserved[8], mask;
} AContext;
_Static_assert(sizeof(ASiginfo) == 128 && offsetof(AContext, r8) == 40 && offsetof(AContext, address) == 216 && offsetof(AContext, mask) == 296,
               "the kernel's layout");

__attribute__((noinline)) static void call_on(void *sp, void *handler, long sig, void *info, void *context) {
  register void *fn __asm__("r12") = handler;
  __asm__ volatile("movq %%rsp, %%rbx\n\tmovq %[sp], %%rsp\n\tcallq *%%r12\n\tmovq %%rbx, %%rsp\n"
                   : "+D"(sig), "+S"(info), "+d"(context), "+r"(fn) : [sp] "a"(sp)
                   : "rbx", "rcx", "r8", "r9", "r10", "r11", "r13", "r14", "r15", "memory", "cc", "xmm0", "xmm1", "xmm2", "xmm3", "xmm4",
                     "xmm5", "xmm6", "xmm7", "xmm8", "xmm9", "xmm10", "xmm11", "xmm12", "xmm13", "xmm14", "xmm15");
}

#define GO_REGISTERS(X) X(r8) X(r9) X(r10) X(r11) X(r12) X(r13) X(r14) X(r15) X(rdi) X(rsi) X(rbp) X(rbx) X(rdx) X(rax) X(rcx) X(rsp) X(rip) X(rflags)

// Whether Go's handler has taken the fault, and the registers are as it left them.
static int go_takes(Module *m, int bus, siginfo_t *info, ucontext_t *context) {
  void *handler = atomic_load(bus ? &m->on_bus : &m->on_segv);
  size_t size = 0;
  char *stack = handler ? bionic_alt_stack(&size) : NULL;
  if (!stack || size < sizeof(AContext) + sizeof(ASiginfo) + 16384) return 0;  // with room for the signals below
  int saved = errno;
  _STRUCT_X86_THREAD_STATE64 *s = &context->uc_mcontext->__ss;
  AContext *a = (AContext *)(((uintptr_t)stack + size - sizeof *a) & ~(uintptr_t)15);
  ASiginfo *i = (ASiginfo *)a - 1;
  memset(i, 0, sizeof *i);
  memset(a, 0, sizeof *a);
  *i = (ASiginfo){.signo = bus ? 7 : 11, .code = info->si_code, .addr = info->si_addr};
  a->stack.sp = stack, a->stack.size = size;
#define TO_GO(r) a->r = s->__##r;
  GO_REGISTERS(TO_GO)
  a->segments = 0x33, a->trap = 14, a->address = (uint64_t)info->si_addr;
  // It is Go code too: it reads %fs and makes system calls, each a signal of its own. The return from this one blocks them again.
  sigset_t ours;
  sigemptyset(&ours);
  sigaddset(&ours, SIGSEGV), sigaddset(&ours, SIGBUS), sigaddset(&ours, SIGSYS);
  pthread_sigmask(SIG_UNBLOCK, &ours, NULL);
  call_on(i, handler, i->signo, i, a);
#define FROM_GO(r) s->__##r = a->r;
  GO_REGISTERS(FROM_GO)
  errno = saved;
  return 1;
}

static void on_go_fault(int sig, siginfo_t *info, void *context) {
  uint8_t *at = (uint8_t *)((ucontext_t *)context)->uc_mcontext->__ss.__rip;
  Module *m = elf_module_for(at);
  if (m && !elf_find(m, "x_cgo_inittls")) m = NULL;
  if (m && (uintptr_t)info->si_addr < GO_BLOCK) {
    uint8_t *page = (uint8_t *)((uintptr_t)at & ~(uintptr_t)(A_PAGE - 1));
    // Another thread may have changed it since this one read it: then it is run again as it is.
    if (at[0] == 0x65 || (reads_fs(at) && !mprotect(page, A_PAGE, PROT_READ | PROT_WRITE | PROT_EXEC))) {
      if (at[0] == 0x64) at[0] = 0x65;  // left writable: another thread may be about to change one there
      return;
    }
  }
  if (m && go_takes(m, sig == SIGBUS, info, context)) return;
  struct sigaction *old = &before_go[sig == SIGBUS];
  if (old->sa_flags & SA_SIGINFO) old->sa_sigaction(sig, info, context);
  else if (old->sa_handler == SIG_DFL) signal(sig, SIG_DFL);  // faults again, and ends the process
  else if (old->sa_handler != SIG_IGN) old->sa_handler(sig);
}

static void watch_go(void) {
  int sigs[] = {SIGSEGV, SIGBUS};
  for (int i = 0; i < 2; i++) {
    if (sigaction(sigs[i], NULL, &before_go[i])) continue;
    struct sigaction sa = before_go[i];
    sa.sa_sigaction = on_go_fault;
    sa.sa_flags = (sa.sa_flags & ~SA_RESETHAND) | SA_SIGINFO | SA_ONSTACK;
    sigaction(sigs[i], &sa, NULL);
  }
}

static pthread_once_t go_once = PTHREAD_ONCE_INIT;

// A library's initializers are next. A Go library's read the word before Go has looked for it, and make system calls.
void x86_before_init(Module *m) {
  jt_alt_install();
  if (elf_find(m, "x_cgo_inittls")) pthread_once(&go_once, watch_go);
}

int bionic_is_go_asking(const char *name, const void *caller) {
  if (!name || strcmp(name, "android_get_device_api_level")) return 0;
  Module *m = elf_module_for(caller);
  if (!m || !elf_find(m, "x_cgo_inittls")) return 0;
  pthread_once(&go_once, watch_go);
  // Go makes its key next, and pthread_key_create gives the lowest that is free.
  int n = atomic_fetch_sub(&go_keys_left, 1);
  if (n > 0) pthread_key_delete(go_keys[n - 1]);
  return 1;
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
      // Android's numbers of the rounding modes and floating-point exceptions are the processor's, as macOS's are, not arm64's.
      E("fegetround", fegetround), E("fesetround", fesetround),
      E("setjmp", _setjmp), E("_setjmp", _setjmp), E("sigsetjmp", _setjmp),
      E("longjmp", _longjmp), E("_longjmp", _longjmp), E("siglongjmp", _longjmp),
  };
  for (size_t i = 0; i < sizeof table / sizeof table[0]; i++) {
    if (!strcmp(table[i].name, name)) return table[i].fn;
  }
  return NULL;
}
