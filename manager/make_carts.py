#!/usr/bin/env python3
"""Rebuild carts.gz from LaunchBox's Metadata.zip: system, names, region letter + picture file."""
import sys, zipfile, gzip, collections
import xml.etree.ElementTree as ET
PLATFORMS = {'Nintendo 64': 'n64', 'Nintendo Entertainment System': 'nes', 'Super Nintendo Entertainment System': 'snes',
             'Nintendo Game Boy': 'gb', 'Nintendo Game Boy Color': 'gbc'}
KINDS = {'Cart - Front': 0, 'Fanart - Cart - Front': 1}
games, names, art = {}, collections.defaultdict(list), collections.defaultdict(list)
def region(r):
    r = r or ''
    if r in ('United States', 'North America', 'Canada'): return 'U'
    if r == 'World': return 'W'
    if r == 'Japan': return 'J'
    if r in ('Europe', 'United Kingdom', 'Germany', 'France', 'Italy', 'Spain', 'Australia', 'The Netherlands', 'Sweden'): return 'E'
    return 'O' if r else '-'
with zipfile.ZipFile(sys.argv[1]) as z, z.open('Metadata.xml') as f:
    context = ET.iterparse(f, events=('start', 'end')); _, root = next(context)
    for event, e in context:
        if event != 'end' or e.tag not in ('Game', 'GameAlternateName', 'GameImage'): continue
        g = e.findtext('DatabaseID')
        if e.tag == 'Game':
            p = PLATFORMS.get(e.findtext('Platform'))
            if p: games[g] = p; names[g].insert(0, e.findtext('Name') or '')
        elif e.tag == 'GameAlternateName': names[g].append(e.findtext('AlternateName') or '')
        elif e.findtext('Type') in KINDS: art[g].append((KINDS[e.findtext('Type')], region(e.findtext('Region')), e.findtext('FileName')))
        root.clear()
out, count = [], collections.Counter()
for g, p in games.items():
    if not art[g]: continue
    count[p] += 1
    clean = lambda s: s.replace('|', ' ').replace('\t', ' ')
    out.append(f"{p}\t{'|'.join(dict.fromkeys(clean(n) for n in names[g] if n))}\t{'|'.join(r + f for _, r, f in sorted(art[g], key=lambda a: a[0]))}")
open(sys.argv[2], 'wb').write(gzip.compress('\n'.join(out).encode(), 9, mtime=0))
print(dict(count))
