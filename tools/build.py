r"""Builds the game folder from the original "Gordi and the Math Invaders" CD, without its installer.

Usage: python tools/build.py [--src iso/gspcd0911a.iso] [--out game]

Math.exe and math.ini come from the installer's cabinet (tools/is6cab.py), everything else from the CD's root.
math.ini gets a [Path] section (the installer wrote it with the folders of that PC) and loses Forcemaximized: the
window is our WING32.DLL's. The CD's Manual.DOC is an RTF document: it becomes Manual.rtf.
Our WING32.DLL and GordiRevived.ini are added by build.bat / tools/make_dist.ps1.

Needs 7-Zip (7z.exe).
"""
import argparse
import hashlib
import shutil
import subprocess
import sys
from pathlib import Path

import is6cab

ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / 'scratch' / 'build_tmp'
EXE_SHA256 = '0c2394224ff074b893bcd3fb87dd07f792e59dcad156f7a8e05373f4ed446c75'
DATA = ['MATH1E.A', 'MATH1E.B', 'MATH1E.C', 'MATH1E.DAT', 'FINALE.AVI', 'MAZE.INI', 'TETRIS.INI', 'SHAPES.INI',
        'DELETE.INI', 'sound.ini', 'MATH.ICO', 'Manual.DOC']


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--src', type=Path, default=ROOT / 'iso' / 'gspcd0911a.iso')
    ap.add_argument('--out', type=Path, default=ROOT / 'game')
    a = ap.parse_args()
    if a.out.exists() and any(a.out.iterdir()):
        sys.exit(f'{a.out} is not empty: remove it first')
    sevenz = shutil.which('7z') or r'C:\Program Files\7-Zip\7z.exe'
    shutil.rmtree(WORK, ignore_errors=True)
    subprocess.run([sevenz, 'x', '-y', f'-o{WORK}', str(a.src), *DATA, 'data1.hdr', 'data1.cab', 'data2.cab'],
                   check=True, stdout=subprocess.DEVNULL)
    a.out.mkdir(parents=True, exist_ok=True)
    cab = {path.name.lower(): raw for _, path, raw in is6cab.files(WORK)}
    exe = cab['math.exe']
    if hashlib.sha256(exe).hexdigest() != EXE_SHA256:
        print('warning: another version of Math.exe than the one the port was made with')
    (a.out / 'Math.exe').write_bytes(exe)
    ini = [line for line in cab['math.ini'].decode('cp1252').splitlines() if not line.lower().startswith('forcemaximized')]
    (a.out / 'math.ini').write_text('\n'.join(['[Path]', 'HDPath=.', 'CDPath=.', '', *ini]) + '\n', 'cp1252', newline='\r\n')
    for name in DATA:
        shutil.move(WORK / name, a.out / ('Manual.rtf' if name == 'Manual.DOC' else name))
    shutil.rmtree(WORK)
    files = [p for p in a.out.rglob('*') if p.is_file()]
    print(f'{a.out}: {len(files)} files, {sum(p.stat().st_size for p in files) / 1e6:.0f} MB')


if __name__ == '__main__':
    main()
