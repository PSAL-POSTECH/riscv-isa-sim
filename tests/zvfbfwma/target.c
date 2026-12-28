// Zvfbfwma and Zfbfmin target: writes inputs, results and fflags to stdout for oracle.py, as 32-bit words behind a
// header {kind, frm, n, fflags}. With an argument it runs the one instruction the argument names and says so.
#include <stdint.h>
#include <stdio.h>

enum { WMA = 1, WIDEN = 2, NARROW = 3, CHUNK = 32 };
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

static const uint16_t bf16s[] = {0x0000, 0x0001, 0x007f, 0x0080, 0x3f80, 0x3f81, 0x3fff, 0x7f7f,
                                 0x7f80, 0x7fc0, 0x7f81, 0x8000, 0x8001, 0x807f, 0x8080, 0xbf80,
                                 0xbf81, 0xbfff, 0xff7f, 0xff80, 0xffc0, 0xff81};
static const uint32_t f32s[] = {0x00000000, 0x00000001, 0x007fffff, 0x00800000, 0x3f800000,
                                0x3f800001, 0x7f7fffff, 0x7f800000, 0x7fc00000, 0x7f800001,
                                0x80000000, 0x80000001, 0x807fffff, 0x80800000, 0xbf800000,
                                0xbf800001, 0xff7fffff, 0xff800000, 0xffc00000, 0xff800001};
static uint32_t acc[CHUNK], out[CHUNK];
static uint16_t vs1[CHUNK], vs2[CHUNK];

static void put(uint32_t kind, uint32_t frm, uint32_t n, uint32_t fflags) {
  uint32_t header[] = {kind, frm, n, fflags};
  fwrite(header, sizeof(header), 1, stdout);
}

// The 32 elements fill groups of four and eight registers at the least VLEN of V, 128.
#define RUN(insn)                                                                                              \
  asm volatile("csrw frm, %[frm]\n csrw fflags, x0\n"                                                          \
               "vsetvli x0, %[n], e32, m8, ta, ma\n vle32.v v8, (%[acc])\n"                                    \
               "vsetvli x0, %[n], e16, m4, ta, mu\n vle16.v v16, (%[vs2])\n vle16.v v20, (%[vs1])\n"           \
               "vlm.v v0, (%[mask])\n fmv.d.x ft0, %[scalar]\n" insn "\n csrr %[fflags], fflags\n"             \
               "vsetvli x0, %[n], e32, m8, ta, ma\n vse32.v v8, (%[out])\n"                                    \
               : [fflags] "=&r"(fflags)                                                                        \
               : [frm] "r"(frm), [n] "r"(n), [acc] "r"(acc), [vs1] "r"(vs1), [vs2] "r"(vs2), [out] "r"(out),   \
                 [mask] "r"(&mask), [scalar] "r"(scalar)                                                       \
               : "memory", "ft0", "v0", "v8", "v9", "v10", "v11", "v12", "v13", "v14", "v15", "v16", "v17",    \
                 "v18", "v19", "v20", "v21", "v22", "v23")

static void put_sums(uint32_t frm, uint64_t n, uint64_t fflags, uint32_t mask) {
  put(WMA, frm, n, fflags);
  for (unsigned i = 0; i < n; i++) {
    uint32_t element[] = {mask >> i & 1, acc[i], vs1[i], vs2[i], out[i]};
    fwrite(element, sizeof(element), 1, stdout);
  }
}

static void sums(uint64_t frm, uint64_t n) {
  uint64_t fflags, scalar = 0;
  uint32_t mask = 0x5ca35ca3;
  RUN("vfwmaccbf16.vv v8, v20, v16, v0.t");
  put_sums(frm, n, fflags, mask);
  RUN("vfwmaccbf16.vv v8, v20, v16");
  put_sums(frm, n, fflags, ~0u);
  for (unsigned i = 0; i < n; i++) vs1[i] = vs1[0];
  scalar = 0xffffffffffff0000 | vs1[0];
  RUN("vfwmaccbf16.vf v8, ft0, v16");
  put_sums(frm, n, fflags, ~0u);
  // A register that does not hold a boxed bf16 reads as the quiet NaN.
  for (unsigned i = 0; i < n; i++) vs1[i] = 0x7fc0;
  scalar = 0xffffffff00003f80;
  RUN("vfwmaccbf16.vf v8, ft0, v16");
  put_sums(frm, n, fflags, ~0u);
}

static uint32_t draw(void) {
  static uint32_t state = 2463534242;
  state ^= state << 13;
  state ^= state >> 17;
  return state ^= state << 5;
}

static void all_sums(uint32_t frm) {
  for (unsigned s = 0; s < COUNT(bf16s); s++)
    for (unsigned first = 0; first < COUNT(bf16s) * COUNT(f32s); first += CHUNK) {
      unsigned n = 0;
      for (unsigned k = first; n < CHUNK && k < COUNT(bf16s) * COUNT(f32s); k++, n++)
        acc[n] = f32s[k % COUNT(f32s)], vs2[n] = bf16s[k / COUNT(f32s)], vs1[n] = bf16s[s];
      sums(frm, n);
    }
  // Factors and sums of about one size, so that the sum's last bits decide.
  for (unsigned chunk = 0; chunk < 100; chunk++) {
    for (unsigned i = 0; i < CHUNK; i++) {
      acc[i] = 0x3d000000 + (draw() & 0x83ffffff);
      vs1[i] = 0x3e00 + (draw() & 0x83ff);
      vs2[i] = 0x3e00 + (draw() & 0x83ff);
    }
    sums(frm, CHUNK);
  }
}

static void widen(void) {
  put(WIDEN, 0, 1 << 16, 0);
  for (uint32_t code = 0; code < 1 << 16; code++) {
    uint16_t cell;
    uint64_t value, fflags;
    asm volatile("csrw fflags, x0\n fmv.h.x ft0, %[code]\n fmv.x.h %[value], ft0\n sh %[value], (%[cell])\n"
                 "flh ft0, (%[cell])\n fcvt.s.bf16 ft1, ft0\n fmv.x.w %[value], ft1\n csrr %[fflags], fflags"
                 : [value] "=&r"(value), [fflags] "=r"(fflags)
                 : [code] "r"(code), [cell] "r"(&cell) : "memory", "ft0", "ft1");
    uint32_t record[] = {code, value, fflags};
    fwrite(record, sizeof(record), 1, stdout);
  }
}

// For each bf16 the f32 halfway to its neighbour and the two beside that.
static void narrow(uint32_t frm) {
  put(NARROW, frm, 3 << 16, 0);
  for (uint32_t code = 0; code < 1 << 16; code++)
    for (uint32_t rest = 0x7fff; rest <= 0x8001; rest++) {
      uint16_t cell;
      uint64_t bits, fflags;
      asm volatile("csrw frm, %[frm]\n csrw fflags, x0\n fmv.w.x ft0, %[in]\n fcvt.bf16.s ft1, ft0\n"
                   "fsh ft1, (%[cell])\n fmv.x.d %[bits], ft1\n csrr %[fflags], fflags"
                   : [bits] "=&r"(bits), [fflags] "=r"(fflags)
                   : [frm] "r"(frm), [in] "r"(code << 16 | rest), [cell] "r"(&cell) : "memory", "ft0", "ft1");
      uint32_t record[] = {code << 16 | rest, bits >> 16 == 0xffffffffffff ? cell : ~0u, fflags};
      fwrite(record, sizeof(record), 1, stdout);
    }
}

// newlib's strcmp and puts for V use vfirst.m, which this Spike does not implement.
static int same(const char *a, const char *b) {
  while (*a && *a == *b) a++, b++;
  return *a == *b;
}

#define AT(sew) "vsetivli x0, 4, " sew ", m1, ta, ma\n"

static int one(const char *name) {
  if (same(name, "vv")) asm volatile(AT("e16") "vfwmaccbf16.vv v8, v4, v5" ::: "v8", "v9");
  else if (same(name, "vf")) asm volatile(AT("e16") "vfwmaccbf16.vf v8, ft0, v5" ::: "v8", "v9");
  else if (same(name, "e8")) asm volatile(AT("e8") "vfwmaccbf16.vv v8, v4, v5" ::: "v8", "v9");
  else if (same(name, "e32")) asm volatile(AT("e32") "vfwmaccbf16.vv v8, v4, v5" ::: "v8", "v9");
  else if (same(name, "narrow")) asm volatile("fcvt.bf16.s ft0, ft0" ::: "ft0");
  else if (same(name, "widen")) asm volatile("fcvt.s.bf16 ft0, ft0" ::: "ft0");
  else if (same(name, "move")) asm volatile("fmv.x.h x0, ft0");
  else return 2;
  fwrite("ran\n", 4, 1, stdout);
  return 0;
}

int main(int argc, char **argv) {
  if (argc > 1) return one(argv[1]);
  for (uint32_t frm = 0; frm < 5; frm++) all_sums(frm);
  widen();
  for (uint32_t frm = 0; frm < 5; frm++) narrow(frm);
  return 0;
}
