// A C++ library of the kind most Android native code is: libc++_shared, exceptions, threads, thread-locals, stack
// protection on every function, stdio, math. Built with the NDK for x86_64 and loaded by harness.c through the Intel
// Mac's ELF loader and Android C library shim (native/), with no JVM and no app.
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#include <cerrno>
#include <fcntl.h>
#include <ftw.h>
#include <pthread.h>
#include <sys/epoll.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <unistd.h>

namespace {
thread_local int tl_counter = 100;
struct Thrown : std::runtime_error { using std::runtime_error::runtime_error; };
int guarded(const char *s) {  // -fstack-protector-all: a local array makes the compiler read and check the guard
  char buf[64];
  strncpy(buf, s, sizeof buf - 1);
  buf[sizeof buf - 1] = 0;
  return (int)strlen(buf);
}
}  // namespace

extern "C" {

int fx_string_and_containers(void) {
  std::map<std::string, std::vector<int>> m;
  for (int i = 0; i < 50; i++) m["k" + std::to_string(i % 7)].push_back(i);
  std::vector<int> all;
  for (auto &kv : m) all.insert(all.end(), kv.second.begin(), kv.second.end());
  std::sort(all.begin(), all.end(), std::greater<int>());
  std::ostringstream os;
  os << all.front() << ',' << all.back() << ',' << m.size();
  return os.str() == "49,0,7" ? 1 : 0;
}

int fx_exceptions(void) {
  int caught = 0;
  try {
    throw Thrown("boom");
  } catch (const std::runtime_error &e) {
    caught += std::strcmp(e.what(), "boom") == 0;
  }
  try {
    std::vector<int> v;
    (void)v.at(3);
  } catch (const std::out_of_range &) {
    caught += 1;
  }
  try {
    auto p = std::make_unique<int[]>(4);
    throw 42;
  } catch (int x) {
    caught += x == 42;
  }
  return caught;  // 3
}

int fx_threads(void) {
  std::mutex mu;
  std::condition_variable cv;
  int done = 0, total = 0;
  std::vector<std::thread> ts;
  for (int i = 0; i < 6; i++) {
    ts.emplace_back([&, i] {
      tl_counter += i;  // each thread has its own
      int mine = tl_counter;
      std::lock_guard<std::mutex> g(mu);
      total += mine;
      if (++done == 6) cv.notify_all();
    });
  }
  {
    std::unique_lock<std::mutex> l(mu);
    cv.wait_for(l, std::chrono::seconds(10), [&] { return done == 6; });
  }
  for (auto &t : ts) t.join();
  return total == 6 * 100 + 15 && tl_counter == 100 ? 1 : 0;
}

int fx_stack_guard(void) { return guarded("a string that fits") == 18 ? 1 : 0; }

int fx_stdio_and_math(void) {
  char buf[128];
  snprintf(buf, sizeof buf, "%d|%5.2f|%s|%lld|%x", 7, 3.14159, "ok", 1234567890123LL, 255);
  double r = std::pow(2.0, 10.0) + std::sin(0.0) + std::sqrt(81.0);
  return std::strcmp(buf, "7| 3.14|ok|1234567890123|ff") == 0 && r == 1033.0 ? 1 : 0;
}

int fx_clock_and_sleep(void) {
  auto a = std::chrono::steady_clock::now();
  std::this_thread::sleep_for(std::chrono::milliseconds(30));
  auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - a).count();
  return ms >= 25 && ms < 2000 ? 1 : 0;
}

int fx_pthread_key_and_once(void) {
  static pthread_key_t key;
  static pthread_once_t once = PTHREAD_ONCE_INIT;
  pthread_once(&once, [] { pthread_key_create(&key, nullptr); });
  pthread_setspecific(key, (void *)0x1234);
  return pthread_getspecific(key) == (void *)0x1234 ? 1 : 0;
}

int fx_static_init(void) {
  static std::string s = std::string("static ") + "init";  // __cxa_guard_acquire / release
  return s == "static init" ? 1 : 0;
}

// The structs and flags whose x86_64 layout is not arm64's. Each answer is a bit, so a failure names itself.
static int walked_size;
int fx_stat_layout(void) {
  int fd = open("layout.tmp", O_CREAT | O_TRUNC | O_RDWR, 0640);
  if (fd < 0 || write(fd, "hello", 5) != 5) return -1;
  auto file = [](const struct stat &s) {
    return S_ISREG(s.st_mode) && (s.st_mode & 0777) == 0640 && s.st_nlink == 1 && s.st_uid == getuid() && s.st_size == 5 &&
           s.st_blksize >= 512 && s.st_blksize <= 1 << 24 && s.st_mtim.tv_sec > 1600000000 && s.st_mtim.tv_nsec < 1000000000;
  };
  struct { struct stat s; unsigned long after; } a;
  int ok = 0;
  memset(&a, 0x5a, sizeof a);
  if (!fstat(fd, &a.s) && file(a.s) && a.after == 0x5a5a5a5a5a5a5a5aul) ok |= 1;
  memset(&a, 0x5a, sizeof a);
  if (!stat("layout.tmp", &a.s) && file(a.s)) ok |= 2;
  memset(&a, 0x5a, sizeof a);
  if (!fstatat(AT_FDCWD, "layout.tmp", &a.s, 0) && file(a.s)) ok |= 4;
  if (!lstat(".", &a.s) && S_ISDIR(a.s.st_mode)) ok |= 8;
  close(fd);
  // From a folder: macOS's nftw refuses to start at a file (ENOTDIR), which Android's takes.
  walked_size = -1;
  mkdir("walk.tmp", 0700);
  rename("layout.tmp", "walk.tmp/file");
  errno = 0;
  int r = nftw("walk.tmp", [](const char *, const struct stat *s, int type, struct FTW *) {
    if (type == FTW_F) walked_size = S_ISREG(s->st_mode) ? (int)s->st_size : -2;
    return type == FTW_D && !S_ISDIR(s->st_mode) ? 1 : 0;
  }, 4, FTW_PHYS);
  if (!r && walked_size == 5) ok |= 16;
  else fprintf(stderr, "nftw: %d, errno %d, size %d\n", r, errno, walked_size);
  unlink("walk.tmp/file");
  rmdir("walk.tmp");
  return ok;  // 31
}

int fx_open_flags(void) {
  int ok = 0, fd = open("flags.tmp", O_CREAT | O_TRUNC | O_RDWR, 0600);
  if (fd < 0) return -1;
  close(fd);
  unlink("flags.lnk");
  if (symlink("flags.tmp", "flags.lnk")) return -2;
  if ((fd = open(".", O_RDONLY | O_DIRECTORY)) >= 0) ok |= 1, close(fd);
  if ((fd = open("flags.tmp", O_RDONLY | O_DIRECTORY)) < 0 && errno == ENOTDIR) ok |= 2;
  if ((fd = open("flags.lnk", O_RDONLY | O_NOFOLLOW)) < 0 && errno == ELOOP) ok |= 4;
  if ((fd = open("flags.tmp", O_RDONLY | O_DIRECT)) >= 0) ok |= 8, close(fd);  // no such flag on a Mac: ignored
  unlink("flags.lnk");
  unlink("flags.tmp");
  return ok;  // 15
}

int fx_epoll_events(void) {
  int ep = epoll_create1(EPOLL_CLOEXEC), p[3][2], ok = 0;
  if (ep < 0) return -1;
  for (int i = 0; i < 3; i++) {
    if (pipe(p[i])) return -2;
    struct epoll_event ev = {};
    ev.events = EPOLLIN;
    ev.data.u64 = 0x1122334400000000ull + (unsigned)i;
    if (epoll_ctl(ep, EPOLL_CTL_ADD, p[i][0], &ev) || write(p[i][1], "x", 1) != 1) return -3;
  }
  struct { struct epoll_event e[3]; unsigned long after; } a;
  memset(&a, 0x5a, sizeof a);
  int n = epoll_wait(ep, a.e, 3, 2000);
  unsigned seen = 0;
  for (int i = 0; i < n && i < 3; i++) {
    uint64_t d = a.e[i].data.u64;
    if (a.e[i].events == EPOLLIN && d >> 32 == 0x11223344 && (uint32_t)d < 3) seen |= 1u << (uint32_t)d;
  }
  if (n == 3) ok |= 1;
  if (seen == 7) ok |= 2;
  if (a.after == 0x5a5a5a5a5a5a5a5aul) ok |= 4;
  for (auto &q : p) close(q[0]), close(q[1]);
  close(ep);
  return ok;  // 7
}

int fx_uname_machine(void) {
  struct utsname u;
  return !uname(&u) && !strcmp(u.machine, "x86_64") ? 1 : 0;
}

}  // extern "C"
