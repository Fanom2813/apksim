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
#include <unistd.h>
#include <pthread.h>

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

}  // extern "C"
