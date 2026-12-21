// Bilinear BGRA with 8-bit fractional weights. Round once, after both axes.
#pragma once
#include <stdint.h>
#include <string.h>

static inline void scaleRowScalar(const uint8_t *a, const uint8_t *b, uint8_t *out,
                                  const int *left, const int *right, const uint16_t *wx,
                                  uint32_t wy, int width) {
  for (int x = 0; x < width; x++) {
    for (int c = 0; c < 4; c++) {
      uint32_t top = a[left[x]+c] * (256u-wx[x]) + a[right[x]+c] * wx[x];
      uint32_t bot = b[left[x]+c] * (256u-wx[x]) + b[right[x]+c] * wx[x];
      out[4*x+c] = (uint8_t)((top * (256-wy) + bot * wy + 32768u) >> 16);
    }
  }
}

#if defined(__x86_64__)
#include <immintrin.h>
#define SCALE_AVX2 __attribute__((target("avx2")))

static inline int readPixel(const uint8_t *p) {
  int v;
  memcpy(&v, p, sizeof v);
  return v;
}

// Four exact 4-byte reads. Border pixels can be repeated and the final source
// pixel may end on a page boundary, so do not load the following pixel.
static inline SCALE_AVX2 __m256i loadChannels(const uint8_t *p, const int *i) {
  return _mm256_cvtepu8_epi16(_mm_setr_epi32(readPixel(p+i[0]), readPixel(p+i[1]),
                                             readPixel(p+i[2]), readPixel(p+i[3])));
}

static inline SCALE_AVX2 __m256i horizontal(const uint8_t *p, const int *l, const int *r, __m256i w) {
  __m256i a = loadChannels(p, l);
  __m256i b = loadChannels(p, r);
  // The exact result is in [0,65280], so modular 16-bit products suffice.
  return _mm256_add_epi16(_mm256_slli_epi16(a, 8), _mm256_mullo_epi16(_mm256_sub_epi16(b, a), w));
}

static SCALE_AVX2 void scaleRowAVX2(const uint8_t *a, const uint8_t *b, uint8_t *out,
                                   const int *left, const int *right, const uint16_t *wx,
                                   uint32_t wy, int width) {
  __m256i weights = _mm256_set1_epi32((wy << 16) | (256-wy));
  __m256i bias = _mm256_set1_epi16(-32768);
  __m256i rounding = _mm256_set1_epi32(32768 * 256 + 32768);
  int x = 0;
  for (; x <= width - 4; x += 4) {
    __m128i four = _mm_loadl_epi64((const __m128i *)(wx+x));
    __m128i pairs = _mm_unpacklo_epi16(four, four);
    __m256i w = _mm256_permutevar8x32_epi32(_mm256_castsi128_si256(pairs),
                                             _mm256_setr_epi32(0,0,1,1,2,2,3,3));
    // Recenter the unsigned horizontal sums for signed multiply-add. Both
    // vertical weights add to 256, so one constant restores the bias.
    __m256i t = _mm256_xor_si256(horizontal(a, left+x, right+x, w), bias);
    __m256i u = _mm256_xor_si256(horizontal(b, left+x, right+x, w), bias);
    __m256i lo = _mm256_madd_epi16(_mm256_unpacklo_epi16(t,u), weights);
    __m256i hi = _mm256_madd_epi16(_mm256_unpackhi_epi16(t,u), weights);
    lo = _mm256_srli_epi32(_mm256_add_epi32(lo, rounding), 16);
    hi = _mm256_srli_epi32(_mm256_add_epi32(hi, rounding), 16);
    __m256i words = _mm256_packs_epi32(lo, hi);
    __m128i pixels = _mm_packus_epi16(_mm256_castsi256_si128(words), _mm256_extracti128_si256(words,1));
    _mm_storeu_si128((__m128i *)(out+4*x), pixels);
  }
  scaleRowScalar(a,b,out+4*x,left+x,right+x,wx+x,wy,width-x);
}
#undef SCALE_AVX2
#endif
