"""Extracts files from a raw S/10 CP/M floppy (3 system tracks, 2K blocks,
16-bit block numbers, 64 directory entries, no skew).
Usage: cpmget.py disk.raw outdir [NAME.EXT ...]  (no names = all files)"""
import os
import sys

d = open(sys.argv[1], 'rb').read()
out = sys.argv[2]
want = {n.upper() for n in sys.argv[3:]}
base = 0x3000
files = {}
for i in range(64):
    e = d[base + 32 * i:base + 32 * i + 32]
    if e[0] == 0xe5:
        continue
    name = bytes(b & 0x7f for b in e[1:9]).decode().strip()
    ext = bytes(b & 0x7f for b in e[9:12]).decode().strip()
    full = name + '.' + ext
    ex = e[12] + 32 * e[14]
    rc = e[15]
    blocks = [e[16 + 2 * k] | e[17 + 2 * k] << 8 for k in range(8)]
    files.setdefault(full, []).append((ex, rc, blocks))
os.makedirs(out, exist_ok=True)
for full, exts in sorted(files.items()):
    if want and full not in want:
        continue
    data = b''
    exts.sort()
    for n, (ex, rc, blocks) in enumerate(exts):
        records = rc if n == len(exts) - 1 else 128
        chunk = b''.join(d[base + b * 2048:base + b * 2048 + 2048] for b in blocks if b)
        data += chunk[:records * 128]
    open(os.path.join(out, full), 'wb').write(data)
    print('%-12s %6d' % (full, len(data)))
