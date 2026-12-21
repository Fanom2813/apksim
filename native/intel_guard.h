// Android x86_64 uses the FS-based bionic stack guard. Darwin does not provide
// that TLS layout. Reuse the per-module read-only guard page of the arm64
// loader. Address translation is restricted to independently decoded sites
// in a reviewed ELF image, never a blind byte search through x86 instructions.
#pragma once
#include <CommonCrypto/CommonDigest.h>

// AndroidX graphics-path 1.0.1, x86_64, as distributed in the demo APK.
// Verified with the NDK's llvm-objdump -d. Addresses are ELF virtual addresses.
static int intel_guard_page(Module *m, const uint8_t *file, size_t size, size_t page) {
  static const uint8_t path_sha[] = {
    0x4e,0x56,0xc9,0x96,0xf1,0x36,0x70,0xe7,0x00,0x82,0x65,0x8d,0xe7,0x88,0x0c,0x40,
    0x20,0xea,0xbf,0x4f,0x25,0xe4,0x33,0x87,0xf8,0x8e,0xd7,0x8a,0x71,0x3f,0xc9,0xf0
  };
  static const uint32_t path_reads[] = {
    0xe64, 0xf9d, 0x136a, 0x14a0, 0x14ca, 0x16c0, 0x1997, 0x19be, 0x1b67, 0x1c37, 0x1cd3, 0x1d10
  };
  // AndroidX DataStore 1.3.0, x86_64. The executable segment's file offset
  // differs from its virtual address in this ELF.
  static const uint8_t counter_sha[] = {
    0x53,0x7b,0x91,0x0d,0x16,0x01,0xba,0x23,0x4d,0xfe,0x17,0x22,0x8b,0xf2,0x2a,0x48,
    0xe5,0x33,0x65,0x29,0xcf,0x00,0x79,0x62,0x13,0xbc,0xc1,0xa7,0xe0,0xe8,0x36,0x7a
  };
  static const uint32_t counter_reads[] = {0x4f08, 0x4f78};
  const uint32_t *reads;
  const uint8_t *expected;
  size_t count;
  switch (size) {
    case 10760:
      reads = path_reads;
      expected = path_sha;
      count = sizeof path_reads / sizeof *path_reads;
      break;
    case 7416:
      reads = counter_reads;
      expected = counter_sha;
      count = sizeof counter_reads / sizeof *counter_reads;
      break;
    default: return 0;
  }
  uint8_t sha[CC_SHA256_DIGEST_LENGTH];
  CC_SHA256(file, (CC_LONG)size, sha);
  if (memcmp(sha, expected, sizeof sha)) return 0;

  m->counter_abi = expected == counter_sha;
  m->tp = m->base + m->size;
  if (map_tp_page(m, page)) return -1;
  for (size_t i = 0; i < count; i++) {
    if (reads[i] + 9 > m->size) return -1;
    uint8_t *p = (uint8_t *)(m->base + reads[i]);
    if (memcmp(p, "\x64\x48\x8b", 3) || (p[3] != 4 && p[3] != 12) ||
        memcmp(p + 4, "\x25\x28\0\0\0", 5)) return -1;
    // Same destination register, same 9-byte footprint, RIP-relative address
    // of slot 5. Entry and exit read the same random guard. Keep every
    // comparison, branch and failure call intact.
    intptr_t distance = (intptr_t)(m->tp + 40) - (intptr_t)(p + 7);
    if (distance < INT32_MIN || distance > INT32_MAX) return -1;
    int32_t disp = (int32_t)distance;
    uint8_t reg = p[3] & 0x38;
    p[0] = 0x48;
    p[1] = 0x8b;
    p[2] = reg | 5;
    memcpy(p + 3, &disp, sizeof disp);
    p[7] = 0x66;
    p[8] = 0x90;
  }
  return 0;
}
