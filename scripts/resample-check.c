// clang -O2 scripts/resample-check.c -o /tmp/resample-check && /tmp/resample-check
#include "../native/resample.h"
#include "../native/pixels.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#if defined(__x86_64__)
enum { N = 4099 };
static uint8_t src[2][N*4+1], ref[N*4+4], got[N*4+4];
static int left[N], right[N];
static uint16_t wx[N];
static volatile unsigned sink;
static double bench(__typeof__(&scaleRowScalar) fn, int w) {
  clock_t start = clock();
  for (int n=0; n<5000; n++) {
    fn(src[0]+1,src[1]+1,got+1,left,right,wx,n%257,w);
    sink += got[1+n%w];
  }
  return (clock()-start)*1e9/CLOCKS_PER_SEC/(5000.0*w);
}
#endif

int main(void) {
#if defined(__x86_64__)
  if (!__builtin_cpu_supports("avx2")) return 0;
  srand(42);
  for (int k=0; k<2; k++)
    for (int i=0; i<=N*4; i++) src[k][i]=rand() & 255;
  for (int x=0; x<N; x++) {
    left[x]=4*(rand()%N);
    right[x]=left[x]==4*(N-1) || x%7==0 ? left[x] : left[x]+4;
    wx[x]=x%257;
  }
  left[0]=right[0]=4*(N-1);
  for (int wy=0; wy<=256; wy++) {
    int widths[]={1,2,3,4,5,15,16,17,31,32,33,617,624,822,2048,2049,N};
    for (unsigned i=0; i<sizeof(widths)/sizeof(*widths); i++) {
      int w=widths[i];
      memset(ref,0x55,sizeof ref);
      memset(got,0x55,sizeof got);
      scaleRowScalar(src[0]+1,src[1]+1,ref+1,left,right,wx,wy,w);
      scaleRowAVX2(src[0]+1,src[1]+1,got+1,left,right,wx,wy,w);
      if (memcmp(ref,got,sizeof got)) {
        fprintf(stderr,"AVX2 mismatch at width %d, wy %d\n",w,wy);
        return 1;
      }
    }
  }
  puts("4369 byte comparisons passed");
  for (int x=0;x<N;x++) { left[x]=4*(x*3/4); right[x]=left[x]+4; }
  int sizes[]={16,128,624,822,1920};
  for (unsigned i=0;i<sizeof(sizes)/sizeof(*sizes);i++) {
    double s=bench(scaleRowScalar,sizes[i]), v=bench(scaleRowAVX2,sizes[i]);
    printf("%d px: scalar %.2f, AVX2 %.2f ns/px (%.2fx)\n",sizes[i],s,v,s/v);
  }
  // pixels.h: whole frames' loops, at every length and offset, in place too, and nothing past the end.
  static uint32_t from[80], plain[80], fast[80];
  for (int i=0;i<80;i++) from[i]=(uint32_t)rand()*2654435761u;
  for (int n=0;n<=64;n++) for (int off=0;off<9;off++) for (int or=0;or<2;or++) {
    uint32_t alpha=or?0xff000000u:0;
    memset(plain,0x55,sizeof plain); memset(fast,0x55,sizeof fast);
    pixels_copy_plain(plain+off,from+off,n,alpha); pixels_copy_avx2(fast+off,from+off,n,alpha);
    int bad=memcmp(plain,fast,sizeof fast);
    pixels_swap_plain(plain+off,from+off,n,alpha); pixels_swap_avx2(fast+off,from+off,n,alpha);
    bad|=memcmp(plain,fast,sizeof fast);
    pixels_swap_avx2(fast+off,fast+off,n,alpha); pixels_copy_plain(plain+off,from+off,n,alpha);
    bad|=memcmp(plain,fast,sizeof fast);
    if (bad) { fprintf(stderr,"pixels.h: AVX2 mismatch at %d pixels, offset %d\n",n,off); return 1; }
  }
  puts("1170 pixel loops passed");
#endif
  return 0;
}
