"""Print sections, imports and text strings of PE files (analysis helper)."""
import re, struct, sys
def info(p):
    d = open(p, 'rb').read(); pe = struct.unpack_from('<I', d, 60)[0]
    n = struct.unpack_from('<H', d, pe+6)[0]; so = pe+24+struct.unpack_from('<H', d, pe+20)[0]
    S = [struct.unpack_from('<8s4I', d, so+40*i) for i in range(n)]
    def off(r):
        for s in S:
            if s[2] <= r < s[2]+max(s[1], s[3]): return r-s[2]+s[4]
    ts = struct.unpack_from('<I', d, pe+8)[0]
    print('==', p, len(d), 'ts', hex(ts), 'base', hex(struct.unpack_from('<I', d, pe+52)[0]), [s[0].rstrip(b'\0').decode() for s in S])
    o = off(struct.unpack_from('<I', d, pe+128)[0]) if struct.unpack_from('<I', d, pe+128)[0] else None
    while o:
        a, _, _, nm, ft = struct.unpack_from('<5I', d, o)
        if not nm: break
        q = off(a or ft); f = []
        while (t := struct.unpack_from('<I', d, q)[0]):
            f.append('#%d' % (t & 0xffff) if t >> 31 else d[off(t)+2:off(t)+60].split(b'\0')[0].decode()); q += 4
        nn = d[off(nm):off(nm)+40].split(b'\0')[0].decode()
        print('  ', nn, len(f), ' '.join(f) if len(f) < 60 or '-v' in sys.argv else ''); o += 20
    return d
for p in [a for a in sys.argv[1:] if a[0] != '-']:
    d = info(p)
    if '-s' in sys.argv:
        for m in re.finditer(rb'[\x20-\x7e]{5,}', d): print('   s', hex(m.start()), m.group().decode()[:150])
