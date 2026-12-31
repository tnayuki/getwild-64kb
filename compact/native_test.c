/* Optional: runs the exact stub bytes from demo.exe in an x86_64 macOS
   process with mock imports, and stops before the intro's entry point. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include "params.h"
#include "model.h"
#include "layout.h"
#define WINFN __attribute__((ms_abi))
#define SPAN (STUB_RVA + 0x4000)

static u8 file[65536], want[STUB_RVA];
static u8 *base;
static int protects;

static void fail(const char *s) { printf("native test FAILED: %s\n", s); exit(1); }

static WINFN void *m_alloc(void *a, u64 n, u32 t, u32 pr)
{
  void *p;
  if (a || t != 0x3000 || pr != 4) fail("VirtualAlloc arguments");
  p = mmap(0, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
  return p == MAP_FAILED ? 0 : p;
}
static WINFN int m_free(void *p, u64 n, u32 t)
{
  if (n || t != 0x8000) fail("VirtualFree arguments");
  return munmap(p, sizeof(Work)) == 0;
}
static WINFN int m_protect(void *p, u64 n, u32 pr, u32 *old)
{
  u64 r = (u64)((u8 *)p - base);
  if (protects == 0 && (r != TEXT_RVA || n != TEXT_LEN || pr != 0x20))
    fail("text protection");
  if (protects == 1 && (r != RDATA_RVA || pr != 2)) fail("rdata protection");
  protects++;
  *old = 4;
  return 1;
}
static WINFN void *m_process(void) { return (void *)-1; }
static WINFN int m_flush(void *h, const void *p, u64 n)
{
  const u16 *f = (const u16 *)(want + FIX_RVA);
  u8 *q = want + RDATA_RVA;
  u32 i;
  if (h != (void *)-1 || p != base + TEXT_RVA || n != TEXT_LEN)
    fail("flush arguments");
  if (protects != 2) fail("protection count");
  for (i = 0; i < FIX_COUNT; i++) {
    q += f[i];
    *(u64u *)q += (u64)base - PREF_BASE;
  }
  for (i = TEXT_RVA; i < IDATA_RVA; i++)
    if (base[i] != want[i]) {
      printf("first difference at RVA %x\n", i);
      fail("image mismatch");
    }
  printf("native stub test OK: image and fixups match, .bss is zero\n");
  exit(0);
}

static u32 rd32(const u8 *p) { return *(const u32u *)p; }

int main(void)
{
  FILE *f = fopen("demo.exe", "rb");
  size_t n;
  u32 pe, i, count;
  void **api;
  if (!f) fail("demo.exe missing");
  n = fread(file, 1, sizeof file, f);
  fclose(f);
  f = fopen("image.bin", "rb");
  if (!f || fread(want, 1, sizeof want, f) != sizeof want) fail("image.bin");
  fclose(f);
  base = mmap(0, SPAN, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
  if (base == MAP_FAILED) fail("mmap");
  pe = rd32(file + 60);
  count = file[pe + 6];
  for (i = 0; i < count; i++) {
    const u8 *s = file + pe + 24 + 240 + 40 * i;
    u32 rva = rd32(s + 12), len = rd32(s + 16), off = rd32(s + 20);
    if (off + (u64)len > n || rva + (u64)len > SPAN) fail("section bounds");
    memcpy(base + rva, file + off, len);
  }
  api = (void **)(base + STUB_IAT);
  api[0] = (void *)m_alloc;
  api[1] = (void *)m_free;
  api[2] = (void *)m_protect;
  api[3] = (void *)m_flush;
  api[4] = (void *)m_process;
  if (mprotect(base + STUB_RVA, SPAN - STUB_RVA, PROT_READ | PROT_EXEC))
    fail("mprotect");
  ((int (WINFN *)(void *))(base + STUB_RVA))(0);
  fail("stub returned early");
  return 1;
}
