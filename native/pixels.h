// Loops over 32-bit pixels that run for every pixel of a frame: 8 at a time on an Intel Mac with AVX2 (all since 2013 but the
// 2013 Mac Pro), otherwise as the compiler makes them for the CPU's baseline.
#ifndef PIXELS_H
#define PIXELS_H
#include <stddef.h>
#include <stdint.h>

// `or` goes into each pixel: 0xff000000 makes it opaque.
static inline void pixels_copy_plain(uint32_t *to, const uint32_t *from, size_t n, uint32_t or) {
  for (size_t i = 0; i < n; i++) to[i] = from[i] | or;
}
// R, G, B, A to B, G, R, A, or back. `to` may be `from`.
static inline void pixels_swap_plain(uint32_t *to, const uint32_t *from, size_t n, uint32_t or) {
  for (size_t i = 0; i < n; i++) to[i] = (from[i] & 0xff00ff00u) | ((from[i] >> 16) & 0xff) | ((from[i] & 0xff) << 16) | or;
}

#ifdef __x86_64__
#include <immintrin.h>
__attribute__((target("avx2"))) static inline void pixels_copy_avx2(uint32_t *to, const uint32_t *from, size_t n, uint32_t or) {
  __m256i all = _mm256_set1_epi32((int)or);
  size_t i = 0;
  for (; i + 8 <= n; i += 8) _mm256_storeu_si256((__m256i *)(to + i), _mm256_or_si256(_mm256_loadu_si256((const __m256i *)(from + i)), all));
  pixels_copy_plain(to + i, from + i, n - i, or);
}
__attribute__((target("avx2"))) static inline void pixels_swap_avx2(uint32_t *to, const uint32_t *from, size_t n, uint32_t or) {
  __m256i all = _mm256_set1_epi32((int)or);
  __m256i order = _mm256_broadcastsi128_si256(_mm_setr_epi8(2, 1, 0, 3, 6, 5, 4, 7, 10, 9, 8, 11, 14, 13, 12, 15));
  size_t i = 0;
  for (; i + 8 <= n; i += 8) {
    __m256i p = _mm256_shuffle_epi8(_mm256_loadu_si256((const __m256i *)(from + i)), order);
    _mm256_storeu_si256((__m256i *)(to + i), _mm256_or_si256(p, all));
  }
  pixels_swap_plain(to + i, from + i, n - i, or);
}
// For memory that nobody on the CPU reads next: written past the caches, which are then not filled with it first. End a run
// of these with pixels_streamed().
__attribute__((target("avx2"))) static inline void pixels_stream_avx2(uint32_t *to, const uint32_t *from, size_t n) {
  size_t i = 0;
  for (; i < n && ((uintptr_t)(to + i) & 31); i++) to[i] = from[i];
  for (; i + 32 <= n; i += 32) {
    const __m256i *f = (const __m256i *)(from + i);
    __m256i a = _mm256_loadu_si256(f), b = _mm256_loadu_si256(f + 1), c = _mm256_loadu_si256(f + 2), d = _mm256_loadu_si256(f + 3);
    __m256i *t = (__m256i *)(to + i);
    _mm256_stream_si256(t, a), _mm256_stream_si256(t + 1, b), _mm256_stream_si256(t + 2, c), _mm256_stream_si256(t + 3, d);
  }
  for (; i < n; i++) to[i] = from[i];
}
static inline void pixels_stream(uint32_t *to, const uint32_t *from, size_t n) {
  if (__builtin_cpu_supports("avx2")) pixels_stream_avx2(to, from, n);
  else __builtin_memcpy(to, from, n * 4);
}
static inline void pixels_streamed(void) { _mm_sfence(); }
static inline void pixels_copy(uint32_t *to, const uint32_t *from, size_t n, uint32_t or) {
  (__builtin_cpu_supports("avx2") ? pixels_copy_avx2 : pixels_copy_plain)(to, from, n, or);
}
static inline void pixels_swap(uint32_t *to, const uint32_t *from, size_t n, uint32_t or) {
  (__builtin_cpu_supports("avx2") ? pixels_swap_avx2 : pixels_swap_plain)(to, from, n, or);
}
#else
#define pixels_copy pixels_copy_plain
#define pixels_swap pixels_swap_plain
#endif
#endif
