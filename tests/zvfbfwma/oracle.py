# Independent IEEE reference for tests/zvfbfwma: exact integers rounded once per frm, tininess after rounding, compared
# value by value and flag set by flag set against the words target.c wrote to the file argv[1].
from array import array
import sys

NX, UF, OF, NV = 1, 2, 4, 16
RNE, RTZ, RDN, RUP, RMM = range(5)
F32, BF16 = 24, 8  # significant bits; both have the exponent range -126 .. 127


def rounded(neg, m, e, frm, bits, least):
    """m * 2^e to `bits` significant bits, the last of them worth at least 2^least: (m, e, inexact)."""
    drop = max(m.bit_length() - bits, least - e)
    if drop <= 0:
        return m, e, False
    kept, rest, half = m >> drop, m & ((1 << drop) - 1), 1 << (drop - 1)
    if frm == RNE:
        up = rest > half or (rest == half and kept & 1)
    elif frm == RMM:
        up = rest >= half
    else:
        up = rest and frm == (RDN if neg else RUP)
    return kept + bool(up), e + drop, rest != 0


def encoded(neg, m, e, frm, bits):
    """The code of m * 2^e in the format of `bits` significant bits, and its flags."""
    sign, least = neg << (bits + 7), -126 - (bits - 1)
    r, re, inexact = rounded(neg, m, e, frm, bits, least)
    top = re + r.bit_length() - 1
    if top > 127:
        infinite = frm in (RNE, RMM) or frm == (RDN if neg else RUP)
        return sign | ((0xff << (bits - 1)) - (not infinite)), OF | NX
    flags = NX * inexact
    if inexact:
        u, ue, _ = rounded(neg, m, e, frm, bits, -10**6)
        flags |= UF * (ue + u.bit_length() - 1 < -126)
    if top < -126 or r == 0:
        return sign | (r << (re - least) if r else 0), flags
    r = r << bits >> r.bit_length()
    return sign | (top + 127 << (bits - 1)) | (r & ((1 << (bits - 1)) - 1)), flags


def decoded(code, bits):
    """(negative, m, e) of a finite code; m is None for an infinity, and 'q' or 's' for a NaN."""
    fraction, exponent = code & ((1 << (bits - 1)) - 1), code >> (bits - 1) & 0xff
    neg = code >> (bits + 7)
    if exponent == 0xff:
        return neg, None if not fraction else "q" if fraction >> (bits - 2) else "s", 0
    return neg, fraction | (exponent > 0) << (bits - 1), max(exponent, 1) - 127 - (bits - 1)


def converted(code, frm, source, target):
    """code of `source` significant bits in the format of `target` ones, and its flags."""
    neg, m, e = decoded(code, source)
    if m in ("q", "s"):
        return 0x1ff << (target - 2), NV * (m == "s")
    if m is None:
        return neg << (target + 7) | 0xff << (target - 1), 0
    return encoded(neg, m, e, frm, target)


def fused(a, b, c, frm):
    """The f32 code of bf16 a times bf16 b plus f32 c, and its flags."""
    (an, am, ae), (bn, bm, be), (cn, cm, ce) = decoded(a, BF16), decoded(b, BF16), decoded(c, F32)
    zero_times_infinity = (am is None and bm == 0) or (am == 0 and bm is None)
    pn = an ^ bn
    nans = [m for m in (am, bm, cm) if m in ("q", "s")]
    if nans or zero_times_infinity:
        return 0x7fc00000, NV * ("s" in nans or zero_times_infinity)
    if am is None or bm is None:
        return (0x7fc00000, NV) if cm is None and cn != pn else (pn << 31 | 0x7f800000, 0)
    if cm is None:
        return cn << 31 | 0x7f800000, 0
    e = min(ae + be, ce)
    total = (-1)**pn * (am * bm << (ae + be - e)) + (-1)**cn * (cm << (ce - e))
    if total == 0:
        return (pn if pn == cn else frm == RDN) << 31, 0
    return encoded(int(total < 0), abs(total), e, frm, F32)


words = array("I", open(sys.argv[1], "rb").read())
checked, bad, at = {1: 0, 2: 0, 3: 0}, 0, 0


def compare(what, want, got):
    global bad
    if want != got:
        bad += 1
        if bad <= 20:
            print("MISMATCH", what, "want", [hex(w) for w in want], "got", [hex(g) for g in got])


while at < len(words):
    kind, frm, n, fflags = words[at:at + 4]
    at += 4
    checked[kind] += n
    if kind == 1:
        flags = 0
        for active, acc, vs1, vs2, out in zip(*[iter(words[at:at + 5 * n])] * 5):
            want, raised = fused(vs1, vs2, acc, frm) if active else (acc, 0)
            flags |= raised
            compare(f"vfwmaccbf16 frm {frm} {vs1:#06x} * {vs2:#06x} + {acc:#010x}", [want], [out])
        compare(f"vfwmaccbf16 frm {frm} fflags of {n}", [flags], [fflags])
        at += 5 * n
        continue
    name, source, target = ("fcvt.s.bf16", BF16, F32) if kind == 2 else ("fcvt.bf16.s", F32, BF16)
    for code, out, raised in zip(*[iter(words[at:at + 3 * n])] * 3):
        compare(f"{name} frm {frm} {code:#x}", list(converted(code, frm, source, target)), [out, raised])
    at += 3 * n
print(f"checked {checked[1]} sums, {checked[2]} widenings, {checked[3]} narrowings; mismatches: {bad}")
sys.exit(bad != 0 or 0 in checked.values())
