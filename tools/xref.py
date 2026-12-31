"""Finds strings of the game's program and the code that uses them, or the callers of an address.

Usage: python tools/xref.py <text> [...]      every string holding the text, with the addresses that refer to it
       python tools/xref.py 0x<address> [...] calls, jumps and pointers to the address
In Math.exe the file offsets are the virtual addresses - 0x400000."""
import pathlib
import re
import struct
import sys

BASE = 0x400000
exe = (pathlib.Path(__file__).resolve().parent.parent / 'decomp' / 'math' / 'Math.exe').read_bytes()


def refs(va):
    out = [f'{BASE + m.start():06x}' for m in re.finditer(re.escape(struct.pack('<I', va)), exe)]
    for m in re.finditer(rb'[\xe8\xe9]', exe):
        o = m.start()
        if BASE + o + 5 + struct.unpack_from('<i', exe, o + 1)[0] == va:
            out.append(f'{BASE + o:06x}{"c" if exe[o] == 0xe8 else "j"}')
    return ' '.join(out) or '-'


for a in sys.argv[1:]:
    if a.startswith('0x'):
        print(a, refs(int(a, 16)))
        continue
    for m in re.finditer(re.escape(a.encode('cp1252')), exe, re.I):
        s = exe.rfind(b'\0', 0, m.start()) + 1
        print(f'{BASE + s:06x} {exe[s:exe.index(0, s)][:70]!r}: {refs(BASE + s)}')
