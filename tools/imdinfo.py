import sys, collections
def tracks(path):
    d = open(path, 'rb').read()
    p = d.index(0x1a) + 1
    while p < len(d):
        mode, cyl, head, nsec, ssz = d[p:p+5]; p += 5
        smap = list(d[p:p+nsec]); p += nsec
        if head & 0x80: p += nsec
        if head & 0x40: p += nsec
        size = 128 << ssz
        for _ in range(nsec):
            t = d[p]; p += 1
            if t == 0: continue
            p += size if t % 2 == 1 else 1
        yield mode, cyl, head & 1, nsec, size, smap
for f in sys.argv[1:]:
    c = collections.Counter()
    first = []
    for mode, cyl, head, nsec, size, smap in tracks(f):
        c[(mode, nsec, size)] += 1
        if cyl < 2 or len(first) < 4: first.append((cyl, head, mode, nsec, size, smap[:3]))
    print(f, dict(c)); [print('  ', x) for x in first[:5]]
