"""Lists or extracts an InstallShield 6 cabinet (data1.hdr + data1.cab, data2.cab ...).

Usage: python tools/is6cab.py <dir with data1.hdr>          list
       python tools/is6cab.py <dir with data1.hdr> outdir   extract into outdir/<group>/<directories>"""
import hashlib
import pathlib
import struct
import sys
import zlib

SPLIT, OBFUSCATED, COMPRESSED, INVALID = 1, 2, 4, 8
RECORD = 0x57


def cstr(d, p): return d[p:d.index(b'\0', p)].decode('cp1252')


def deobfuscate(data):
    out = bytearray(len(data))
    for i, b in enumerate(data):
        b ^= 0xd5
        out[i] = ((b >> 2 | b << 6) - i % 0x47) & 0xff
    return bytes(out)


def groups(d, desc):
    for i in range(71):
        o = struct.unpack_from('<I', d, desc + 0x3e + 4 * i)[0]
        while o:
            name, group, o = struct.unpack_from('<III', d, desc + o)
            yield cstr(d, desc + name), *struct.unpack_from('<II', d, desc + group + 0x12)


def entries(d):
    assert d[:4] == b'ISc(' and struct.unpack_from('<I', d, 4)[0] >> 12 & 15 == 6, 'not an InstallShield 6 header'
    desc = struct.unpack_from('<I', d, 12)[0]
    table = desc + struct.unpack_from('<I', d, desc + 0xc)[0]
    ndirs, = struct.unpack_from('<I', d, desc + 0x1c)
    nfiles, records = struct.unpack_from('<II', d, desc + 0x28)
    dirs = [cstr(d, table + o) for o in struct.unpack_from(f'<{ndirs}I', d, table)]
    named = list(groups(d, desc))
    for i in range(nfiles):
        p = table + records + i * RECORD
        flags, size, csize, offset = struct.unpack_from('<HQQQ', d, p)
        md5 = d[p + 26:p + 42]
        name, folder = struct.unpack_from('<IH', d, p + 58)
        volume, = struct.unpack_from('<H', d, p + 85)
        if flags & INVALID or not name or not offset: continue
        group = next((n for n, first, last in named if first <= i <= last), '')
        yield group, pathlib.PureWindowsPath(dirs[folder], cstr(d, table + name)), flags, size, csize, offset, md5, volume


def files(folder):
    folder = pathlib.Path(folder)
    for group, path, flags, size, csize, offset, md5, volume in entries((folder / 'data1.hdr').read_bytes()):
        assert not flags & SPLIT, f'{path}: split between two cabinets, not supported'
        with open(folder / f'data{volume}.cab', 'rb') as f:
            f.seek(offset)
            raw = f.read(csize if flags & COMPRESSED else size)
        if flags & OBFUSCATED: raw = deobfuscate(raw)
        if flags & COMPRESSED:
            out, p = [], 0
            while p < len(raw):
                n, = struct.unpack_from('<H', raw, p)
                out.append(zlib.decompress(raw[p + 2:p + 2 + n], -15))
                p += 2 + n
            raw = b''.join(out)
        assert len(raw) == size and hashlib.md5(raw).digest() == md5, f'{path}: damaged'
        yield group, path, raw


def main():
    for group, path, raw in files(sys.argv[1]):
        print(f'{len(raw):10} {group} | {path}')
        if len(sys.argv) > 2:
            out = pathlib.Path(sys.argv[2], group, *path.parts)
            out.parent.mkdir(parents=True, exist_ok=True)
            out.write_bytes(raw)


if __name__ == '__main__':
    main()
