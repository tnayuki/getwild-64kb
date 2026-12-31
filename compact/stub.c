/* Native startup code. All API pointers come from the static import table. */
#include "params.h"
#include "model.h"
#include "layout.h"

static const Par par = PAR_INIT;

typedef void *(*AllocFn)(void *, u64, u32, u32);
typedef int (*FreeFn)(void *, u64, u32);
typedef int (*ProtectFn)(void *, u64, u32, u32 *);
typedef int (*FlushFn)(void *, const void *, u64);
typedef void *(*ProcessFn)(void);
typedef int (*EntryFn)(void *);

__attribute__((section(".text.start"))) int start(void *peb)
{
  u8 *base = (u8 *)start - STUB_RVA;
  void **api = (void **)(base + STUB_IAT);
  u32 *old = (u32 *)(base + OLD_RVA);
  const u16 *f = (const u16 *)(base + FIX_RVA);
  u8 *p;
  u32 i;
  Work *w = ((AllocFn)api[0])(0, sizeof(Work), 0x3000, 4);
  if (!w) return 1;
  unpack(base, w, base + PAYLOAD_RVA, &par);
  ((FreeFn)api[1])(w, 0, 0x8000);

  p = base + RDATA_RVA;
  for (i = 0; i < FIX_COUNT; i++) {
    p += *f++;
    *(u64u *)p += (u64)base - PREF_BASE;
  }
  /* RW -> RX for code, RW -> R for constants and unwind data. */
  if (!((ProtectFn)api[2])(base + TEXT_RVA, TEXT_LEN, 0x20, old)) return 1;
  if (!((ProtectFn)api[2])(base + RDATA_RVA,
                           XDATA_RVA + XDATA_LEN - RDATA_RVA, 2, old))
    return 1;
  ((FlushFn)api[3])(((ProcessFn)api[4])(), base + TEXT_RVA, TEXT_LEN);
  return ((EntryFn)(base + ENTRY_RVA))(peb);
}
