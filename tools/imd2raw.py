"""Converts an IMD image to a raw image: cylinder, head, then sectors in ID order.
Missing or unreadable sectors are filled with zeros. Usage: imd2raw.py in.imd out.raw"""
import sys

d = open(sys.argv[1], 'rb').read()
p = d.index(0x1a) + 1
tracks = {}
while p < len(d):
    mode, cyl, head, nsec, ssz = d[p:p + 5]
    p += 5
    smap = list(d[p:p + nsec])
    p += nsec
    if head & 0x80:
        p += nsec
    if head & 0x40:
        p += nsec
    size = 128 << ssz
    secs = {}
    for s in smap:
        t = d[p]
        p += 1
        if t == 0:
            data = bytes(size)
        elif t % 2 == 1:
            data = d[p:p + size]
            p += size
        else:
            data = bytes([d[p]]) * size
            p += 1
        secs[s] = data
    tracks[(cyl, head & 1)] = [secs[s] for s in sorted(secs)]
out = b''.join(b''.join(tracks[k]) for k in sorted(tracks))
open(sys.argv[2], 'wb').write(out)
print(len(tracks), 'tracks', len(out), 'bytes')
