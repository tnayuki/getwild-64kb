"""Versioned recovery record for the GET WILD demo built by ../build.sh.

The seven MinGW sections, library interface and artwork model are specific to
this project. Only their sizes and the offsets of the demo's own symbols vary.
"""
from dataclasses import dataclass
from hashlib import sha256
from pathlib import Path
import re
import struct
import subprocess
import zlib

# 62 bytes before the file-recovery delta in the data section. No sidecar.
RECORD = struct.Struct('<4s4HI5H32sI')
TAG = b'GW01'
INFO = 40
# Each import layout has a unique packed length, already in the file header.
# Keep offline recovery of the earlier player working after the D3D11 port.
# Values are the original directory size, IAT offset, IAT size and API digest.
DX11 = (0xde8, 0x3a8, 0x308, 'dcbf2c45b4bd206ceacb617c7971d8fe57f226bad1a024885c3074db767bb16f')
LAYOUTS = {
    2616: DX11,  # Separate lookup tables for Direct3D and its compiler.
    2582: DX11,  # Earlier builds used only the IAT.
    3024: (0x1098, 0x438, 0x3a8, '22c7088822afc6fb3502c4ee387956b7587657b44a02129df6d3e716cc8ed73a'),
}
ORIGINAL = '4aa5c40d30af3bd94c8bf9ca71ac407a4bbe37fa4a733d6e64db558870cd72bc'


def need(ok, message):
    if not ok:
        raise SystemExit('ERROR: ' + message)


def align(n, a):
    return (n + a - 1) // a * a


def check_imports(libs, length=None):
    # Compare names independently of
    # addresses, since a larger drawing can move the section by one page.
    names = [dll.lower()+b'!'+sym for dll, _, slots in libs for hint, sym in slots
             if hint is not None]
    digest=sha256(b'\0'.join(names)).hexdigest()
    for size,(_,_,width,expected) in LAYOUTS.items():
        if digest == expected and length in (None,size) and (len(names)+len(libs))*8==width:
            return size
    raise SystemExit('ERROR: unexpected GET WILD imports')


@dataclass(frozen=True)
class Profile:
    text: int
    rdata: int
    pdata: int
    xdata: int
    bss: int
    art: int
    length: int
    start: int
    reloc: int
    count: int
    digest: bytes
    imports: int

    def __post_init__(self):
        need(0 < self.start < self.text <= 65535 and 0 < self.art <
             self.art+self.length < self.rdata <= 65535, 'invalid GET WILD code or art range')
        need(0 < self.pdata <= 4096 and self.pdata % 12 == 0 and
             0 < self.xdata <= 4096 and 0 < self.bss <= 1024*1024 and
             0 < self.reloc <= 512 and 0 < self.count <= 128,
             'unsupported GET WILD build dimensions')

    def record(self):
        return RECORD.pack(TAG, self.text, self.rdata, self.pdata, self.xdata, self.bss,
                           self.art, self.length, self.start, self.reloc, self.count,
                           self.digest, 0)

    def sections(self):
        # Mirror this project's linker alignment, including zero-filled .bss.
        rva, off = 0x1000, 0x400
        for name, n in [('.text',self.text), ('.rdata',self.rdata), ('.pdata',self.pdata),
                        ('.xdata',self.xdata), ('.bss',self.bss), ('.idata',LAYOUTS[self.imports][0]),
                        ('.reloc',self.reloc)]:
            yield name, n, rva, None if name == '.bss' else off
            rva += align(n, 4096)
            if name != '.bss':
                off += align(n, 512)


def current(image, opt, secs, fixes, imports):
    """Check the exact project sources, object and assets from the current link."""
    need(image == Path('../player.exe').read_bytes(), 'stale GET WILD player')
    inc = Path('../../artwork.inc').read_text()
    need(inc.count('{(unsigned char *)&') == 21 and
         all(s in inc for s in ('bodyKeys[117][5]', 'voiceData[', 'sceneSource[',
                                'lateData[', 'captionData[', 'eventColumns[')),
         'unexpected GET WILD artwork tables')
    matched = re.search(r'packedArt\[\] = \{([\d,\s]+)\};', inc)
    need(matched, 'missing packedArt in artwork.inc')
    art = bytes(map(int, re.findall(r'\d+', matched[1])))
    syms = subprocess.check_output(['x86_64-w64-mingw32-nm', '../player.o'], text=True)
    labels = {n: int(v, 16) for v, n in re.findall(r'^([0-9a-fA-F]+) [trT] (\w+)$', syms, re.M)}
    need(labels.keys() >= {'packedArt', 'title', 'artBlocks', 'draw', 'start'}
         and ' U decodeArt' in syms, 'missing GET WILD player symbols')
    text, data, pdata, xdata, bss, _, reloc = secs
    rdata = image[data[4]:data[4]+data[1]]
    need(rdata[labels['title']:].startswith(b'GET WILD 64KB\0'), 'missing GET WILD title')
    offset = labels['packedArt']
    need(offset+len(art) <= labels['artBlocks'] < len(rdata)
         and rdata[offset:offset+len(art)] == art, 'player and artwork.inc differ')
    need(struct.unpack_from('<I', opt, 16)[0] == 0x1000 + labels['start'], 'wrong GET WILD entry')
    print(f'GET WILD 64KB: {len(art)} artwork bytes match the freshly linked player')
    return Profile(text[1], data[1], pdata[1], xdata[1], bss[1], offset, len(art),
                   labels['start'], reloc[1], len(fixes), sha256(image).digest(), imports)


def position(exe):
    need(512 <= len(exe) <= 65536 and exe[:2] == b'MZ' and exe[64:68] == b'PE\0\0',
         'expected GET WILD x64 demo')
    ilen, plen, rlen = struct.unpack_from('<III', exe, INFO)
    offset = 512 + ilen + plen
    need(ilen in LAYOUTS and plen and rlen > RECORD.size and offset + rlen <= len(exe),
         'invalid GET WILD recovery lengths')
    return offset


def seal(exe):
    offset = position(exe)
    data = bytearray(exe)
    struct.pack_into('<I', data, offset + RECORD.size - 4, zlib.crc32(data))
    return bytes(data)


def saved(exe):
    # Only the first, pre-record demo needs the legacy profile.
    if sha256(exe).hexdigest() == ORIGINAL:
        return Profile(0xa810, 0x96a0, 0x2f4, 0x574, 0x604e0, 0x10a0, 30335, 0x8b53, 68, 24,
                       bytes.fromhex('abe37cbab80556c0b67ae51a056b0c27d2e493df2da56ed4d05dbe9211bd683e'),3024), 0
    offset = position(exe)
    tag, *fields, crc = RECORD.unpack_from(exe, offset)
    need(tag == TAG, 'missing GET WILD recovery record')
    check = bytearray(exe)
    struct.pack_into('<I', check, offset + RECORD.size - 4, 0)
    need(zlib.crc32(check) == crc, 'damaged GET WILD demo (CRC32 mismatch)')
    return Profile(*fields,struct.unpack_from('<I',exe,INFO)[0]), RECORD.size
