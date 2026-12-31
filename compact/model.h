/* Bitwise context-mixing model and decoder for this one build.
   Include params.h first. Only basic IEEE float operations are used, so
   results match on arm64 and x64 when compiled with -ffp-contract=off. */
#ifndef MODEL_H
#define MODEL_H
typedef unsigned char u8;
typedef signed short s16;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef u32 __attribute__((aligned(1), may_alias)) u32u;
typedef u64 __attribute__((aligned(1), may_alias)) u64u;

#ifndef TBITS
#define TBITS 24                 /* 2^TBITS slots of 4 bytes */
#endif
#define NIN   (NCTX * 2)
#define NSEL  4
#define HK    0x9E3779B97F4A7C15ULL

#include "getwild.h"
#define PREF_BASE  0x140000000ULL

#define NREG 6
static const u32 REG[NREG][2] = {
  { TEXT_RVA, TEXT_LEN },
  { RDATA_RVA, BLOB_RVA - RDATA_RVA },
  { BLOB_RVA + BLOB_LEN, RDATA_RVA + RDATA_LEN - BLOB_RVA - BLOB_LEN },
  { PDATA_RVA, PDATA_LEN },
  { XDATA_RVA, XDATA_LEN },
  { FIX_RVA, FIX_COUNT * 2 }
};

typedef struct { float lr, w0, lin; u32 limit; u16 mask[NCTX]; } Par;
typedef struct { s16 p; u8 n, chk; } Slot;

/* H[0..7]  previous bytes, newest first
   H[8]     parser state (text) or 64 + alignment (data)
   H[9]     opcode, H[10] modrm, H[11] [12] [14] older opcodes,
   H[13]    older modrm, H[15] prefixes */
typedef struct { u32 H[16], imm, p66; } Px;

typedef struct {
  u32 c0;
  float pr;
  float *sel[NSEL];
  Px px[2];
  u64 cx[NCTX];
  Slot *s[NCTX];
  float x[NIN];
  float st[4096];
  float w[NSEL][256][NIN];
  Slot t[1u << TBITS];
} Work;

/* One nibble per one-byte opcode, even opcode in the low nibble.
   1 = modrm, 2 = imm8, 4 = imm32 */
static const u8 __attribute__((aligned(1))) OPT[128] = {
  0x11,0x11,0x42,0x00,0x11,0x11,0x42,0x00,
  0x11,0x11,0x42,0x00,0x11,0x11,0x42,0x00,
  0x11,0x11,0x42,0x00,0x11,0x11,0x42,0x00,
  0x11,0x11,0x42,0x00,0x11,0x11,0x42,0x00,
  0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
  0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
  0x00,0x10,0x00,0x00,0x54,0x32,0x00,0x00,
  0x22,0x22,0x22,0x22,0x22,0x22,0x22,0x22,
  0x53,0x33,0x11,0x11,0x11,0x11,0x11,0x11,
  0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
  0x00,0x00,0x00,0x00,0x42,0x00,0x00,0x00,
  0x22,0x22,0x22,0x22,0x44,0x44,0x44,0x44,
  0x33,0x00,0x00,0x53,0x00,0x00,0x20,0x00,
  0x11,0x11,0x00,0x00,0x11,0x11,0x11,0x11,
  0x22,0x22,0x22,0x22,0x44,0x20,0x00,0x00,
  0x00,0x00,0x00,0x11,0x00,0x00,0x00,0x11
};

/* Approximate x64 instruction parser. A misparse only costs compression:
   encoder and decoder always make the same decisions.
   States: 0 opcode, 5 opcode after prefix, 1 after 0F, 2 after 0F38/0F3A,
   3 modrm, 4 sib, 16+n displacement, 32+n pc-relative, 48+n immediate
   (n = bytes left). Field contents never influence the state. */
static __attribute__((noinline)) void parse(Px *x, u32 c)
{
  u32 *H = x->H, s = H[8], a, m, rel = 0;
  if (s >= 16) {
    if (--s & 15) goto out;
    goto imm;
  }
  if (s == 4) {
    m = H[10] >> 6;
    if (!m && (c & 7) == 5) m = 2;
    goto disp;
  }
  if (s == 3) {
    H[13] = H[10];
    H[10] = c;
    if ((H[9] | 1) == 0xF7 && !(c & 0x30))
      x->imm = H[9] == 0xF6 ? 1 : 4 - 2 * x->p66;
    m = c >> 6;
    if (m == 3) goto imm;
    if ((c & 7) == 4) { s = 4; goto out; }
    if (!m && (c & 7) == 5) { s = 36; goto out; }
    goto disp;
  }
  if (s == 0) { H[15] = 0; x->p66 = 0; x->imm = 0; }
  if (s == 1) {
    if (c == 0x38 || c == 0x3A) {
      x->imm = c == 0x3A;
      s = 2;
      goto out;
    }
    a = 1;
    if (c == 0x05 || c == 0x0B || c == 0x31 || c == 0xA2 ||
        (c & 0xF8) == 0xC8) a = 0;
    if ((c & 0xFC) == 0x70 || c == 0xC2 || c == 0xC6 || c == 0xBA) a = 3;
    rel = (c & 0xF0) == 0x80;
    c |= 0x100;
  } else if (s == 2) {
    a = 1;
    c |= 0x200;
  } else {
    if ((c & 0xF0) == 0x40 || (c & 0xFC) == 0x64 ||
        (c & 0xFE) == 0xF2 || c == 0xF0) {
      H[15] = H[15] << 8 | c;
      if (c == 0x66) x->p66 = 1;
      s = 5;
      goto out;
    }
    if (c == 0x0F) { s = 1; goto out; }
    a = OPT[c >> 1] >> ((c & 1) * 4) & 7;
    rel = (c & 0xFE) == 0xE8;
  }
  H[14] = H[12];
  H[12] = H[11];
  H[11] = H[9];
  H[9] = c;
  if (rel) { s = 36; goto out; }
  if (a & 2) x->imm = 1;
  if (a & 4) {
    x->imm = 4 - 2 * x->p66;
    if ((c & 0xF8) == 0xB8 && (H[15] & 0xF8) == 0x48) x->imm = 8;
  }
  if (a & 1) { s = 3; goto out; }
  goto imm;
disp:
  if (m) { s = 14 + 3 * m; goto out; }
imm:
  s = x->imm ? 48 + x->imm : 0;
  x->imm = 0;
out:
  H[8] = s;
}

static void model_init(Work *w)
{
  /* Approximate ln(p/(1-p)) by summing its derivative. */
  float s = -8.8947f;
  int i;
  for (i = 0; i < 4096; i++) {
    w->st[i] = s;
    s += 1.0f / (float)(i + 1) + 1.0f / (float)(4095 - i);
  }
}

/* Probability that the next bit is 1, scaled to 1..65535. */
static u32 predict(Work *w, const Par *q)
{
  u32 i, k, hits = 0;
  float d = 0, e;
  for (i = 0; i < NCTX; i++) {
    u64 v = (w->cx[i] + w->c0) * HK;
    Slot *s = w->t + (v >> (64 - TBITS));
    u8 chk = (u8)(v >> 32);
    if (s->chk != chk) { s->p = 0; s->n = 0; s->chk = chk; }
    hits += s->n != 0;
    w->s[i] = s;
    w->x[2 * i] = w->st[(s->p >> 4) + 2048];
    w->x[2 * i + 1] = (float)s->p * q->lin;
  }
  w->sel[0] = w->w[0][w->c0];
  w->sel[1] = w->w[1][w->px[0].H[8]];
  w->sel[2] = w->w[2][hits];
  w->sel[3] = w->w[3][w->px[0].H[0]];
  for (i = 0; i < NIN; i++) {
    float a = q->w0;
    for (k = 0; k < NSEL; k++) a += w->sel[k][i];
    d += a * w->x[i];
  }
  /* exp(-d) as (1 - d/1024)^1024 */
  e = 1.0f - d * (1.0f / 1024.0f);
  for (i = 0; i < 10; i++) e = e * e;
  w->pr = 1.0f / (1.0f + e);
  return (u32)(int)(w->pr * 65534.0f) + 1;
}

static void learn(Work *w, const Par *q, int bit)
{
  u32 i, k;
  float g = ((float)bit - w->pr) * q->lr;
  int target = bit ? 32767 : -32768;
  for (i = 0; i < NIN; i++) {
    float u = g * w->x[i];
    for (k = 0; k < NSEL; k++) w->sel[k][i] += u;
  }
  for (i = 0; i < NCTX; i++) {
    Slot *s = w->s[i];
    s->p = (s16)(s->p + (target - s->p) * 2 / (2 * s->n + 3));
    if (s->n < q->limit) s->n++;
  }
  w->c0 = w->c0 * 2 + (u32)bit;
}

static void end_byte(Work *w, const Par *q, const u8 *p, int text)
{
  u32 *H = w->px[0].H, i, j, m;
  for (j = 7; j; j--) H[j] = H[j - 1];
  H[0] = *p;
  if (text) {
    parse(&w->px[0], *p);
  } else {
    H[8] = 64 + ((u32)(u64)p & 3);
    H[9] = p[-11];
    H[10] = p[-15];
  }
  for (i = 0; i < NCTX; i++) {
    u64 h;
    m = q->mask[i];
    h = m + 1;
    for (j = 0; m; j++, m >>= 1)
      if (m & 1) h = (h + H[j] + 1) * HK;
    w->cx[i] = h;
  }
}

/* base: zeroed, page-aligned RVA-indexed image. w: zeroed.
   in: raw blob followed by the arithmetic-coded stream. */
static void unpack(u8 *base, Work *w, const u8 *in, const Par *q)
{
  u32 n, r, i, x = 0, x1 = 0, x2 = 0xffffffffu;
  u8 *p = base + BLOB_RVA;
  u32 *d;
  Px *y;
  n = BLOB_LEN;
  do *p++ = *in++; while (--n);
  model_init(w);
  for (i = 0; i < 4; i++) x = x << 8 | *in++;
  for (r = 0; r < NREG; r++) {
    p = base + REG[r][0];
    n = REG[r][1];
    do {
      w->c0 = 1;
      do {
        u32 mid = x1 + (u32)(((u64)(x2 - x1) * predict(w, q)) >> 16);
        int bit = x <= mid;
        if (bit) x2 = mid; else x1 = mid + 1;
        learn(w, q, bit);
        while (!((x1 ^ x2) >> 24)) {
          x1 <<= 8;
          x2 = x2 << 8 | 255;
          x = x << 8 | *in++;
        }
      } while (w->c0 < 256);
      *p = (u8)w->c0;
      end_byte(w, q, p, r == 0);
      p++;
    } while (--n);
  }
  /* Undo the big-endian absolute form of pc-relative operands. */
  y = &w->px[1];
  p = base + TEXT_RVA;
  for (i = TEXT_RVA + 4; i <= TEXT_RVA + TEXT_LEN; i++) {
    if (y->H[8] == 36) *(u32u *)p = __builtin_bswap32(*(u32u *)p) - i;
    parse(y, *p++);
  }
  /* Undo .pdata deltas. The bytes just before .pdata are zero. */
  d = (u32 *)(base + PDATA_RVA);
  for (i = 0; i < PDATA_LEN / 12; i++) {
    d[0] += d[-2];
    d[1] += d[0];
    d[2] += d[-1];
    d += 3;
  }
}
#endif
