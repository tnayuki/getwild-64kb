#!/usr/bin/env python3
"""Build or check this project's GET WILD x64 demo in a temporary build directory.
Restore works offline from a GET WILD EXE and the codec source alone.
"""
import project
from project import INFO, need, align as up
import hashlib
import os
import re
import struct
import subprocess
import sys

LIMIT = 65536
CC = "x86_64-w64-mingw32-gcc"
API = ["VirtualAlloc", "VirtualFree", "VirtualProtect",
       "FlushInstructionCache", "GetCurrentProcess"]


def configure(p):
    """Use the same layout for the host tests, offline recovery and demo."""
    global PROFILE, SECTIONS, PLAYER_SIZE, IDATA, IAT, STUB_IAT, FIX, STUB
    global IDATA_LEN, IAT_LEN, IAT_ALL
    PROFILE = p
    SECTIONS = list(p.sections())
    PLAYER_SIZE = SECTIONS[-1][3] + 512
    IDATA = SECTIONS[5][2]
    IDATA_LEN, offset, IAT_LEN, _ = project.LAYOUTS[p.imports]
    IAT = IDATA + offset
    IAT_ALL = IAT_LEN + 8 * (len(API) + 1)
    STUB_IAT = IAT + IAT_LEN
    FIX, STUB = IDATA + 0x12000, IDATA + 0x13000
    fields = dict(BLOB_RVA=SECTIONS[1][2]+p.art, BLOB_LEN=p.length,
                  ENTRY_RVA=0x1000+p.start, FIX_COUNT=p.count, FIX_RVA=FIX,
                  OLD_RVA=STUB-16, STUB_RVA=STUB)
    for name, size, addr, _ in SECTIONS:
        key = name[1:].upper()
        fields[key+'_RVA'] = addr
        fields[key+'_LEN'] = size
    with open('getwild.h', 'w') as f:
        print('/* Generated GET WILD 64KB layout. */', file=f)
        for name, value in fields.items():
            print(f'#define {name} {value:#x}', file=f)


def bind_current():
    d = read("player.exe")
    opt, secs = headers(d)
    need([s[0] for s in secs] == [".text", ".rdata", ".pdata", ".xdata",
                                   ".bss", ".idata", ".reloc"], "GET WILD section layout")
    mem = load(d)
    ilen=project.check_imports(imports(mem, secs[5][2]))
    configure(project.current(d, opt, secs, relocs(mem, *directories(opt)[5]), ilen))


def run(*cmd):
    print("+", " ".join(cmd), flush=True)
    subprocess.run(cmd, check=True)


def capture(*cmd):
    return subprocess.run(cmd, check=True, stdout=subprocess.PIPE,
                          universal_newlines=True).stdout


def read(name):
    with open(name, "rb") as f:
        return f.read()


def write(name, data):
    with open(name, "wb") as f:
        f.write(data)


def u32(b, o):
    return struct.unpack_from("<I", b, o)[0]


def headers(d):
    need(len(d) >= 512, "file too short")
    pe = u32(d, 60)
    need(d[:2] == b"MZ" and d[pe:pe + 4] == b"PE\0\0", "not a PE file")
    count = struct.unpack_from("<H", d, pe + 6)[0]
    osz = struct.unpack_from("<H", d, pe + 20)[0]
    opt = d[pe + 24:pe + 24 + osz]
    need(osz == 240 and opt[:2] == b"\x0b\x02", "unexpected optional header")
    secs = []
    for i in range(count):
        s = struct.unpack_from("<8sIIIIIIHHI", d, pe + 24 + osz + 40 * i)
        secs.append((s[0].rstrip(b"\0").decode(), s[1], s[2], s[3], s[4], s[9]))
    return opt, secs


def directories(opt):
    return [struct.unpack_from("<II", opt, 112 + 8 * i) for i in range(16)]


def load(d):
    opt, secs = headers(d)
    need(0 < u32(opt, 56) <= 2*1024*1024, "GET WILD image size")
    mem = bytearray(u32(opt, 56))
    for _, vsize, rva, rsize, off, _ in secs:
        n = min(vsize, rsize)
        need(off + n <= len(d) and rva + n <= len(mem), "section bounds")
        mem[rva:rva + n] = d[off:off + n]
    return mem


def cstr(m, a):
    return bytes(m[a:m.index(0, a)])


def imports(m, rva):
    res = []
    while True:
        _, _, _, name, ft = struct.unpack_from("<5I", m, rva)
        if not name:
            return res
        slots, a = [], ft
        while True:
            v = struct.unpack_from("<Q", m, a)[0]
            if not v:
                break
            if v >> 63:
                slots.append((None, v & 0xffff))
            else:
                slots.append((struct.unpack_from("<H", m, v)[0], cstr(m, v + 2)))
            a += 8
        res.append((cstr(m, name), ft, slots))
        rva += 20


def relocs(m, a, size):
    """All non-padding base relocations as (type, rva)."""
    res, end = [], a + size
    need(end <= len(m), "relocation directory bounds")
    while a + 8 <= end:
        page, n = struct.unpack_from("<II", m, a)
        if not n:
            break
        need(n >= 8 and a + n <= end, "bad relocation block")
        for o in range(a + 8, a + n - 1, 2):
            e = struct.unpack_from("<H", m, o)[0]
            if e >> 12:
                res.append((e >> 12, page + (e & 4095)))
        a += n
    return res


def check_hash(d, what):
    need(len(d) == PLAYER_SIZE, what + " size mismatch")
    need(hashlib.sha256(d).digest() == PROFILE.digest, what + " SHA256 mismatch")


def player():
    d = read("player.exe")
    check_hash(d, "player.exe")
    opt, secs = headers(d)
    need(len(secs) == len(SECTIONS), "section count mismatch")
    for s, (name, vsize, rva, off) in zip(secs, SECTIONS):
        need(s[:3] == (name, vsize, rva) and (off is None or s[4] == off),
             "section layout mismatch at " + name)
    need(u32(opt, 16) == 0x1000 + PROFILE.start, "entry point mismatch")
    need(struct.unpack_from("<Q", opt, 24)[0] == 0x140000000, "image base")
    need(struct.unpack_from("<II", opt, 32) == (4096, 512), "alignment")
    need(struct.unpack_from("<H", opt, 68)[0] == 2, "not a GUI image")
    dirs = directories(opt)
    need(dirs[1] == (IDATA, IDATA_LEN) and dirs[12] == (IAT, IAT_LEN)
         and dirs[3] == (SECTIONS[2][2], PROFILE.pdata), "data directory mismatch")
    for i in range(16):
        need(i in (1, 3, 5, 12) or dirs[i] == (0, 0),
             "unsupported data directory %d" % i)
    return d, opt


def flat(d):
    m = load(d)
    img = bytearray(STUB)
    for _, vsize, rva, _ in SECTIONS[:4]:
        img[rva:rva + vsize] = m[rva:rva + vsize]
    found = relocs(m, SECTIONS[-1][2], PROFILE.reloc)
    need(all(t == 10 for t, _ in found), "unexpected relocation type")
    fix = sorted(x for _, x in found)
    need(len(fix) == len(set(fix)) == PROFILE.count, "unexpected GET WILD fixups")
    prev = SECTIONS[1][2]
    need(all(prev <= x <= prev+PROFILE.rdata-8 for x in fix), "fixup outside .rdata")
    for i, x in enumerate(fix):
        struct.pack_into("<H", img, FIX + 2 * i, x - prev)
        prev = x
    return img


# ---- whole-file recovery -------------------------------------------------
# The original file is predicted from the decoded sections, the import list
# and the known linker layout. Only bytes that differ from the prediction are
# stored, as (varint skip, varint count, literal bytes) records.

def predict_header():
    h = bytearray(0x400)
    h[0:28] = bytes.fromhex("4d5a90000300000004000000ffff0000"
                            "b80000000000000040000000")
    struct.pack_into("<I", h, 60, 0x80)
    text = (bytes.fromhex("0e1fba0e00b409cd21b8014ccd21")
            + b"This program cannot be run in DOS mode.\r\r\n$")
    h[64:64 + len(text)] = text
    h[0x80:0x98] = b"PE\0\0" + struct.pack(
        "<HHIIIHH", 0x8664, len(SECTIONS), 0, 0, 0, 240, 0x22e)
    struct.pack_into(
        "<HBBIIIIIQII6HIIIIHHQQQQII", h, 0x98,
        0x20b, 2, 0, up(PROFILE.text, 512), PLAYER_SIZE-SECTIONS[1][3],
        up(PROFILE.bss, 512), 0x1000+PROFILE.start, 0x1000,
        0x140000000, 4096, 512, 4, 0, 0, 0, 5, 2,
        0, SECTIONS[-1][2]+4096, 0x400, 0, 2, 0x160,
        0x200000, 0x1000, 0x100000, 0x1000, 0, 16)
    for i, v in ((1, (IDATA, IDATA_LEN)), (3, (SECTIONS[2][2], PROFILE.pdata)),
                 (5, (SECTIONS[-1][2], PROFILE.reloc)), (12, (IAT, IAT_LEN))):
        struct.pack_into("<II", h, 0x98 + 112 + 8 * i, *v)
    flags = [0x60000020, 0x40000040, 0x40000040, 0x40000040,
             0xC0000080, 0xC0000040, 0x42000040]
    offs = [s[3] for s in SECTIONS if s[3] is not None] + [PLAYER_SIZE]
    for i, (name, vsize, rva, off) in enumerate(SECTIONS):
        rsize = 0 if off is None else offs[offs.index(off) + 1] - off
        struct.pack_into("<8sIIIIIIHHI", h, 0x98 + 240 + 40 * i,
                         name.encode(), vsize, rva, rsize, off or 0,
                         0, 0, 0, 0, flags[i])
    return h


def predict_idata(imps, mode):
    b = bytearray(0x4000)
    name_align, dll_align = 1 << (mode & 3), 1 << (mode >> 2 & 3)
    cur = IAT + IAT_LEN - IDATA
    for _, ft, slots in imps:
        for j, (hint, sym) in enumerate(slots):
            if hint is None:
                v = 1 << 63 | sym
            else:
                cur = up(cur, name_align)
                s = struct.pack("<H", hint) + sym + b"\0"
                b[cur:cur + len(s)] = s
                v = IDATA + cur
                cur += len(s)
            struct.pack_into("<Q", b, ft - IDATA + 8 * j, v)
            struct.pack_into("<Q", b, ft - IAT_LEN - IDATA + 8 * j, v)
    for i, (name, ft, slots) in enumerate(imps):
        cur = up(cur, dll_align)
        if mode & 16:
            # GNU ld emits one descriptor RVA per symbol ahead of each
            # library name. Recreate that redundancy for offline comparison.
            # Modes 0..15 keep the original recovery format unchanged.
            refs = struct.pack('<I', IDATA + 20*i) * len(slots)
            b[cur:cur + len(refs)] = refs
            cur += len(refs)
        b[cur:cur + len(name)] = name
        struct.pack_into("<5I", b, 20 * i, ft - IAT_LEN, 0, 0, IDATA + cur, ft)
        cur += len(name) + 1
    return b[:up(IDATA_LEN,512)]


def predict_reloc(img):
    pages, x = {}, SECTIONS[1][2]
    for d in struct.unpack_from(f"<{PROFILE.count}H", img, FIX):
        x += d
        pages.setdefault(x & ~4095, []).append(0xa000 | (x & 4095))
    b = bytearray()
    for page, e in sorted(pages.items()):
        if len(e) & 1:
            e.append(0)
        b += struct.pack("<II%dH" % len(e), page, 8 + 2 * len(e), *e)
    return b[:0x200].ljust(0x200, b"\0")


def predict_file(img, imps, mode):
    f = bytearray(PLAYER_SIZE)
    f[:0x400] = predict_header()
    for _, vsize, rva, off in SECTIONS[:4]:
        f[off:off + vsize] = img[rva:rva + vsize]
    ia, rel = SECTIONS[5][3], SECTIONS[6][3]
    f[ia:rel] = predict_idata(imps, mode)
    f[rel:] = predict_reloc(img)
    need(len(f) == PLAYER_SIZE, "internal prediction size")
    return f


def varint(n):
    b = bytearray()
    while n > 127:
        b.append(n & 127 | 128)
        n >>= 7
    b.append(n)
    return b


def make_patch(guess, want):
    b, pos, i, n = bytearray(), 0, 0, len(want)
    while True:
        while i < n and guess[i] == want[i]:
            i += 1
        if i == n:
            return b
        start, end, j = i, i + 1, i + 1
        while j < n and j - end < 3:      # absorb gaps of one or two bytes
            if guess[j] != want[j]:
                end = j + 1
            j += 1
        b += varint(start - pos) + varint(end - start) + want[start:end]
        pos = i = end


def apply_patch(f, b):
    i = pos = 0

    def number():
        nonlocal i
        v = shift = 0
        while True:
            need(i < len(b) and shift < 28, "damaged recovery data")
            c = b[i]
            i += 1
            v |= (c & 127) << shift
            shift += 7
            if c < 128:
                return v

    while i < len(b):
        pos += number()
        n = number()
        need(n and i + n <= len(b) and pos + n <= len(f),
             "damaged recovery data")
        f[pos:pos + n] = b[i:i + n]
        i += n
        pos += n
    return bytes(f)


def make_recovery(d, img, imps):
    best = None
    for mode in range(32):
        b = bytes([mode]) + make_patch(predict_file(img, imps, mode), d)
        if best is None or len(b) < len(best):
            best = b
    return best


def recover(exe):
    """Original file and decoded image, using nothing but demo.exe bytes."""
    saved, skip = project.saved(exe)
    need(saved == PROFILE, "profile differs from the GET WILD build")
    _, secs = headers(exe)
    need([s[0] for s in secs] == [".image", ".idata", ".stub"],
         "demo.exe section layout")
    ilen, plen, rlen = struct.unpack_from("<III", exe, INFO)
    need(ilen and plen and rlen and ilen + plen + rlen <= secs[1][3],
         "demo.exe has no valid recovery information")
    mem = load(exe)
    p = IDATA + ilen
    write("payload.bin", mem[p:p + plen])
    run("./codec", "unpack")
    img = read("restored.bin")
    need(len(img) == STUB, "restored.bin size")
    rec = mem[p + plen + skip:p + plen + rlen]
    imps = imports(mem, IDATA)[:-1]
    project.check_imports(imps,PROFILE.imports)
    return apply_patch(predict_file(img, imps, rec[0]), rec[1:]), img


# ---- demo.exe ------------------------------------------------------------

def make_idata(d):
    """Compact import table; every original IAT slot keeps its RVA."""
    imps = imports(load(d), IDATA)
    project.check_imports(imps,PROFILE.imports)
    hole_end = IAT - IDATA
    buf = bytearray(hole_end + IAT_ALL)
    cur = 20 * (len(imps) + 2)
    desc_len = cur

    def alloc(data, align=2):
        nonlocal cur
        a = up(cur, align)
        if a + len(data) <= hole_end:
            buf[a:a + len(data)] = data
            cur = a + len(data)
            return IDATA + a
        buf.extend(bytes(up(len(buf), align) - len(buf)))
        a = len(buf)
        buf.extend(data)
        return IDATA + a

    reloc = alloc(struct.pack("<IIHH", IDATA, 12, 0, 0), 4)
    names = {}

    def dll(n):
        k = n.lower()
        if k not in names:
            names[k] = alloc(n + b"\0", 1)
        return names[k]

    for i, (name, ft, slots) in enumerate(imps):
        need(IAT <= ft and ft + 8 * len(slots) + 8 <= IAT + IAT_LEN,
             "IAT range mismatch")
        struct.pack_into("<5I", buf, 20 * i, 0, 0, 0, dll(name), ft)
        for j, (hint, sym) in enumerate(slots):
            if hint is None:
                v = 1 << 63 | sym
            else:
                v = alloc(struct.pack("<H", hint) + sym + b"\0")
            struct.pack_into("<Q", buf, ft - IDATA + 8 * j, v)
    struct.pack_into("<5I", buf, 20 * len(imps), 0, 0, 0,
                     dll(b"KERNEL32.dll"), STUB_IAT)
    for j, sym in enumerate(API):
        v = alloc(b"\0\0" + sym.encode() + b"\0")
        struct.pack_into("<Q", buf, STUB_IAT - IDATA + 8 * j, v)
    # Graphics layers such as DXVK need the original names after Windows
    # has bound the IAT. Preserve independent, terminated lookup tables.
    for i, (name, ft, slots) in enumerate(imps):
        if name.lower() in (b"d3d11.dll", b"d3dcompiler_47.dll"):
            start = ft - IDATA
            lookup = alloc(buf[start:start + 8 * (len(slots) + 1)], 8)
            struct.pack_into("<I", buf, 20 * i, lookup)
    need(len(buf)==PROFILE.imports, "packed import length mismatch")
    return buf, desc_len, reloc, imps


def make_codec():
    run("clang", "-O2", "-ffp-contract=off", "-fno-strict-aliasing",
        "-pthread", "codec.c", "-lm", "-o", "codec")


def check_stub_relocs():
    """The stub runs at any base without fixups, so none may exist."""
    obj = read("stub.o")
    machine, count = struct.unpack_from("<HH", obj, 0)
    need(machine == 0x8664, "stub.o is not a plain x64 COFF object")
    osz = struct.unpack_from("<H", obj, 16)[0]
    for i in range(count):
        s = 20 + osz + 40 * i
        ptr, n = u32(obj, s + 24), struct.unpack_from("<H", obj, s + 32)[0]
        for j in range(n):
            t = struct.unpack_from("<H", obj, ptr + 10 * j + 8)[0]
            need(t not in (1, 2),      # ADDR64, ADDR32
                 "absolute address in stub.o; use STUB_OPT=-O1")
    exe = read("stub.exe")
    opt, secs = headers(exe)
    mem = load(exe)
    areas = [directories(opt)[5]]
    areas += [(s[2], s[1]) for s in secs if s[0] == ".reloc"]
    for rva, size in areas:
        if size:
            found = relocs(mem, rva, size)
            need(not found, "stub.exe has base relocations: "
                 + ", ".join("type %d at 0x%x" % r for r in found)
                 + "; use STUB_OPT=-O1")
    print("stub has no base relocations")


def make_stub():
    # The decoder's branch layout otherwise spills into another 512-byte sector.
    run(CC, os.environ.get("STUB_OPT", "-O1"), "-fno-guess-branch-probability",
        "-ffreestanding", "-fno-builtin",
        "-ffp-contract=off", "-fno-strict-aliasing",
        "-fno-tree-loop-distribute-patterns", "-fno-asynchronous-unwind-tables",
        "-fno-unwind-tables", "-fno-exceptions", "-fno-stack-protector",
        "-fno-ident", "-fcf-protection=none", "-mno-stack-arg-probe",
        "-c", "stub.c", "-o", "stub.o")
    run(CC, "-nostdlib", "-Wl,-T,stub.ld", "-Wl,-e,start",
        "-Wl,--image-base,0x140000000", "stub.o", "-o", "stub.exe")
    check_stub_relocs()
    syms = capture("x86_64-w64-mingw32-nm", "stub.exe")
    m = re.search(r"^([0-9a-fA-F]+) T start$", syms, re.M)
    need(m and int(m.group(1), 16) == 0x140001000,
         "start is not first in the stub")
    dis = capture("x86_64-w64-mingw32-objdump", "-d", "stub.exe")
    if not re.search(r"jmp\s+\*%", dis):
        print("note: final transfer is a call, not a tail jump; the stub "
              "frame stays on the stack")
    run("x86_64-w64-mingw32-objcopy", "-O", "binary", "-j", ".text",
        "stub.exe", "stub.bin")
    # Removed trailing zeros are supplied again by section zero fill.
    return read("stub.bin").rstrip(b"\0")


def make_pe(opt, idata, stub, desc_len, reloc, info):
    r_idata, r_stub = up(len(idata), 512), up(len(stub), 512)
    v_stub = up(len(stub), 4096)
    o = bytearray(opt)
    struct.pack_into("<IIIII", o, 4, r_stub, r_idata, IDATA-0x1000, STUB, STUB)
    struct.pack_into("<III", o, 56, STUB + v_stub, 512, 0)
    flags = struct.unpack_from("<H", o, 70)[0]
    struct.pack_into("<H", o, 70, flags | 0x0140)   # ASLR and DEP
    struct.pack_into("<I", o, 108, 16)
    o[112:240] = bytes(128)
    for i, v in ((1, (IDATA, desc_len)), (3, (SECTIONS[2][2], PROFILE.pdata)),
                 (5, (reloc, 12)), (12, (IAT, IAT_ALL))):
        struct.pack_into("<II", o, 112 + 8 * i, *v)
    dos = bytearray(64)
    dos[:2] = b"MZ"
    struct.pack_into("<III", dos, INFO, *info)
    struct.pack_into("<I", dos, 60, 64)
    coff = b"PE\0\0" + struct.pack("<HHIIIHH", 0x8664, 3, 0, 0, 0, 240, 0x22)

    def sec(name, vs, rva, rs, off, ch):
        return struct.pack("<8sIIIIIIHHI", name, vs, rva, rs, off, 0, 0, 0, 0, ch)

    head = bytes(dos) + coff + bytes(o)
    head += sec(b".image", IDATA-0x1000, 0x1000, 0, 0, 0xC0000080)
    head += sec(b".idata", STUB - IDATA, IDATA, r_idata, 512, 0xC0000040)
    head += sec(b".stub", v_stub, STUB, r_stub, 512 + r_idata, 0x60000020)
    need(len(head) <= 512, "headers too large")
    return (head.ljust(512, b"\0") + bytes(idata).ljust(r_idata, b"\0")
            + stub.ljust(r_stub, b"\0"))


def verify(d):
    exe = read("demo.exe")
    need(len(exe) <= LIMIT, "demo.exe too large")
    opt, secs = headers(exe)
    need(all(s[5] & 0xA0000000 != 0xA0000000 for s in secs), "W+X section")
    need(struct.unpack_from("<H", opt, 70)[0] & 0x140 == 0x140, "ASLR/DEP")
    need(struct.unpack_from("<H", opt, 68)[0] == 2, "subsystem")
    a, b = imports(load(d), IDATA), imports(load(exe), IDATA)
    need([(n.lower(), f, s) for n, f, s in a]
         == [(n.lower(), f, s) for n, f, s in b[:-1]], "imports differ")
    need([s[1].decode() for s in b[-1][2]] == API, "stub imports differ")
    lo, size = directories(opt)[12]
    need(all(lo <= f and f + 8 * len(s) + 8 <= lo + size for _, f, s in b),
         "IAT slot outside the declared IAT directory")
    mem = load(exe)
    for i, (name, ft, slots) in enumerate(b):
        if name.lower() in (b"d3d11.dll", b"d3dcompiler_47.dll"):
            lookup = u32(mem, IDATA + 20 * i)
            length = 8 * (len(slots) + 1)
            need(lookup % 8 == 0 and lo + size <= lookup and
                 lookup + length <= IDATA + PROFILE.imports and
                 mem[lookup:lookup + length] == mem[ft:ft + length],
                 "missing or mismatched Direct3D import lookup table")
    got_file, got = recover(exe)
    want = flat(d)
    for name, vsize, rva, _ in SECTIONS[:4]:
        need(got[rva:rva + vsize] == want[rva:rva + vsize], name + " differs")
        print("  %-7s identical  sha256 %s" % (
            name, hashlib.sha256(got[rva:rva + vsize]).hexdigest()))
    need(got == bytes(want), "fixup list or padding differs")
    need(got_file == d, "recovered file differs from player.exe")
    check_hash(got_file, "recovered file")
    print("verify OK: all %d original file bytes recovered, all %d import "
          "slots inside the IAT directory"
          % (len(got_file), sum(len(s) for _, _, s in b)))


def native():
    run("clang", "-arch", "x86_64", "-O1", "-fno-strict-aliasing",
        "native_test.c", "-o", "native_test")
    run("./native_test")


def restore():
    make_codec()
    data, _ = recover(read("demo.exe"))
    check_hash(data, "recovered file (do model.h and params.h match the "
               "build that made demo.exe?)")
    write("recovered.exe", data)
    print("recovered.exe: %d bytes, sha256 %s"
          % (len(data), hashlib.sha256(data).hexdigest()))


def main():
    args = sys.argv[1:]
    if args == ["restore"]:               # never touches player.exe
        configure(project.saved(read("demo.exe"))[0])
        restore()
        return
    is_tune = len(args) == 2 and args[0] == "tune" and args[1].isdigit()
    need(not args or args in (["verify"], ["native"]) or is_tune,
         "usage: build.py [verify | native | restore | tune SECONDS]")
    bind_current()
    d, opt = player()
    img = flat(d)
    write("image.bin", img)
    if args == ["native"]:
        native()
        return
    make_codec()
    if is_tune:
        run("./codec", "tune", args[1], str(os.cpu_count() or 4))
        return
    if args == ["verify"]:
        verify(d)
        return

    run("./codec", "pack")
    payload = read("payload.bin")
    idata, desc_len, reloc, imps = make_idata(d)
    recovery = PROFILE.record() + make_recovery(d, img, imps)
    info = (len(idata), len(payload), len(recovery))
    payload_rva = IDATA + len(idata)
    idata += payload + recovery
    need(IDATA + len(idata) + 64 <= FIX, "payload overlaps scratch area")
    with open("layout.h", "w") as f:
        f.write("/* Generated by build.py. */\n"
                "#define STUB_IAT 0x%x\n#define PAYLOAD_RVA 0x%x\n"
                "#define PAYLOAD_LEN %d\n"
                % (STUB_IAT, payload_rva, len(payload)))
    stub = make_stub()
    need(len(stub) <= 0x4000, "stub unexpectedly large")
    exe = make_pe(opt, idata, stub, desc_len, reloc, info)
    print("headers 512, imports %d, payload %d, recovery %d, stub %d, "
          "padding %d" % (info + (len(stub),
                                  len(exe) - 512 - len(idata) - len(stub))))
    print("total %d, limit %d, spare %d" % (len(exe), LIMIT, LIMIT - len(exe)))
    need(len(exe) <= LIMIT, f"GET WILD too large by {len(exe)-LIMIT} bytes. Previous EXE kept.")
    exe = project.seal(exe)
    write("demo.exe", exe)
    try:
        verify(d)
        native()
    except BaseException:
        os.replace("demo.exe", "demo.rejected.exe")
        print("checks failed; output kept as demo.rejected.exe",
              file=sys.stderr)
        raise
    print("demo.exe sha256", hashlib.sha256(exe).hexdigest())


if __name__ == "__main__":
    main()
