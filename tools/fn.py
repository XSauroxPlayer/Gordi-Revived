"""Prints decompiled functions of the game, without the code that frees its strings.

Usage: python tools/fn.py [-n max lines] <address inside it> [...]"""
import bisect
import pathlib
import re
import sys

D = pathlib.Path(__file__).resolve().parent.parent / 'decomp' / 'math'
src = (D / 'all.c').read_text(encoding='utf-8', errors='replace')
heads = [(int(m.group(1), 16), m.start()) for m in re.finditer(r'^// ===== \S+ @ ([0-9a-f]{8}) =====', src, re.M)]
start = dict(heads)
order = sorted(p for _, p in heads)
size = {int(a, 16): int(n) for a, _, n in
        (x.split('\t')[:3] for x in (D / 'functions.tsv').read_text().splitlines()[1:] if x.count('\t') > 1) if n.isdigit()}
addrs = sorted(start)
FREE = re.compile(r'\n *LOCK\(\);\n.*?UNLOCK\(\);\n *if \([^{]*\{\n[^}]*\n *\}(?=\n)')
args, limit = sys.argv[1:], 150
if args[0] == '-n':
    limit, args = int(args[1]), args[2:]
for a in args:
    v = int(a, 16)
    i = bisect.bisect_right(addrs, v) - 1
    if i < 0 or v > addrs[i] + size.get(addrs[i], 0) + 0x40:
        print(f'{a}: not in a known function (nearest {addrs[i]:06x}); see tools/disasm.py')
        continue
    p = start[addrs[i]]
    j = bisect.bisect_right(order, p)
    text = re.sub(FREE, '', src[p:order[j] if j < len(order) else None])
    text = re.sub(r'ATL::CStringT<.*?>_>_>(?=::|\*| \*)', 'CString', text, flags=re.S)
    lines = [x[:130] for x in text.splitlines() if x.strip() and not re.match(r' *(LOCK|UNLOCK)\(\);|  \w[\w ]* \**\w+( \[\d+\])?;$', x)]
    print('\n'.join(lines[:limit] + ([f'... {len(lines) - limit} more lines'] if len(lines) > limit else [])))
