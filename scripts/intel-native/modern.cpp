// What a library built for Android 10 and later does that one for Android 8 (fixture.cpp) does not: thread-locals through
// __tls_get_addr, where an older target has the compiler emulate them. And Linux system calls by x86_64's own numbers.
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <thread>
#include <dirent.h>
#include <fcntl.h>
#include <linux/futex.h>
#include <setjmp.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace {
thread_local int counter = 100;
thread_local char zeroed[300];
}  // namespace

extern "C" {

__attribute__((noinline)) int *mod_counter(void) { return &counter; }

int mod_thread_locals(void) {
  int ok = 0, other = 0, other_zero = 1;
  *mod_counter() += 5;
  memset(zeroed, 1, sizeof zeroed);
  std::thread([&] {
    other = *mod_counter() += 1;
    for (char c : zeroed) other_zero &= c == 0;
  }).join();
  if (*mod_counter() == 105) ok |= 1;
  if (other == 101) ok |= 2;
  if (other_zero) ok |= 4;
  return ok;  // 7
}

// The older calls, which arm64 has not, and newer ones.
int mod_file_calls(void) {
  int ok = 0;
  struct stat s;
  int fd = (int)syscall(SYS_open, "calls.tmp", O_CREAT | O_TRUNC | O_RDWR, 0600);
  if (fd >= 0 && syscall(SYS_write, fd, "hello", 5) == 5) ok |= 1;
  if (!syscall(SYS_stat, "calls.tmp", &s) && S_ISREG(s.st_mode) && s.st_size == 5) ok |= 2;
  if (!syscall(SYS_rename, "calls.tmp", "calls2.tmp") && !syscall(SYS_access, "calls2.tmp", F_OK)) ok |= 4;
  char b[8] = {};
  if (syscall(SYS_lseek, fd, 0L, SEEK_SET) == 0 && syscall(SYS_read, fd, b, sizeof b) == 5 && !strcmp(b, "hello")) ok |= 8;
  if (!syscall(SYS_close, fd) && !syscall(SYS_unlink, "calls2.tmp")) ok |= 16;
  if (syscall(SYS_open, "calls2.tmp", O_RDONLY) == -1 && errno == ENOENT) ok |= 32;
  return ok;  // 63
}

int mod_process_calls(void) {
  int ok = 0;
  if (syscall(SYS_getpid) == getpid()) ok |= 1;
  if (syscall(SYS_gettid) == gettid()) ok |= 2;
  if (syscall(499) == -1 && errno == ENOSYS) ok |= 4;
  return ok;  // 7
}

// Android's jmp_buf is smaller than macOS's: what comes after it must be as it was.
int mod_setjmp(void) {
  struct { jmp_buf buf; uint64_t after[8]; } a;
  struct { sigjmp_buf buf; uint64_t after[8]; } b;
  memset(&a, 0x5a, sizeof a);
  memset(&b, 0x5a, sizeof b);
  volatile int ok = 0, jumps = 0;
  if (int r = setjmp(a.buf)) ok |= r == 7 ? 1 : 0;
  else longjmp(a.buf, 7);
  if (int r = sigsetjmp(b.buf, 1)) ok |= r == 9 ? 2 : 0;
  else siglongjmp(b.buf, 9);
  for (uint64_t v : a.after) jumps += v == 0x5a5a5a5a5a5a5a5aull;
  for (uint64_t v : b.after) jumps += v == 0x5a5a5a5a5a5a5a5aull;
  if (jumps == 16) ok |= 4;
  return ok;  // 7
}

static int folder(DIR *d) {
  int files = 0, folders = 0;
  for (struct dirent *e; d && (e = readdir(d));) {
    files += e->d_type == DT_REG && !strcmp(e->d_name, "a file");
    folders += e->d_type == DT_DIR && (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..") || !strcmp(e->d_name, "a folder"));
  }
  return files == 1 && folders == 3;
}

int mod_folders(void) {
  int ok = 0;
  mkdir("list.tmp", 0700);
  mkdir("list.tmp/a folder", 0700);
  close(open("list.tmp/a file", O_CREAT | O_RDWR, 0600));
  DIR *d = opendir("list.tmp");
  if (folder(d)) ok |= 1;
  if (d) rewinddir(d);
  if (folder(d)) ok |= 2;
  if (d) closedir(d);
  d = fdopendir(open("list.tmp", O_RDONLY | O_DIRECTORY));
  if (folder(d)) ok |= 4;
  if (d) closedir(d);
  unlink("list.tmp/a file");
  rmdir("list.tmp/a folder");
  rmdir("list.tmp");
  return ok;  // 7
}

// The futexes of Swift's and Rust's locks: one that knows its owner, and a wait for some of the wakers with a deadline.
int mod_futexes(void) {
  int ok = 0;
  uint32_t lock = 0, word = 1;
  uint32_t me = (uint32_t)gettid();
  if (!syscall(SYS_futex, &lock, FUTEX_LOCK_PI_PRIVATE, 0, nullptr, nullptr, 0) && (lock & FUTEX_TID_MASK) == me) ok |= 1;
  int other = 0;
  std::thread([&] {
    if (syscall(SYS_futex, &lock, FUTEX_TRYLOCK_PI_PRIVATE, 0, nullptr, nullptr, 0) == -1) other = errno;
  }).join();
  if (other == EAGAIN || other == EWOULDBLOCK) ok |= 2;
  if (!syscall(SYS_futex, &lock, FUTEX_UNLOCK_PI_PRIVATE, 0, nullptr, nullptr, 0) && !(lock & FUTEX_TID_MASK)) ok |= 4;
  struct timespec until;
  clock_gettime(CLOCK_MONOTONIC, &until);
  until.tv_nsec += 20000000;
  if (until.tv_nsec >= 1000000000) until.tv_nsec -= 1000000000, until.tv_sec++;
  if (syscall(SYS_futex, &word, FUTEX_WAIT_BITSET_PRIVATE, 1, &until, nullptr, 1) == -1 && errno == ETIMEDOUT) ok |= 8;
  if (syscall(SYS_futex, &word, FUTEX_WAIT_PRIVATE, 2, nullptr, nullptr, 0) == -1 && errno == EAGAIN) ok |= 16;
  return ok;  // 31
}

}  // extern "C"
