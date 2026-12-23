#!/usr/bin/env python3
"""Rebuild cheats.gz: which cheat files RetroArch's database has, as "system<tab>file name".
Usage: make_cheats.py <clone of libretro/libretro-database>/cht cheats.gz"""
import glob, gzip, os, re, sys

FOLDERS = {'N64': 'Nintendo - Nintendo 64', 'NES': 'Nintendo - Nintendo Entertainment System',
           'SNES': 'Nintendo - Super Nintendo Entertainment System', 'GB': 'Nintendo - Game Boy', 'GBC': 'Nintendo - Game Boy Color'}
out = []
for system, folder in FOLDERS.items():
    for path in sorted(glob.glob(os.path.join(glob.escape(sys.argv[1]), folder, '*.cht'))):
        name = os.path.basename(path)[:-4]
        # Rumble triggers for emulators, codes for a device whose format is not known, and hacked dumps.
        if '(Rumbles)' in name or '(Xploder)' in name or '[' in name: continue
        text = open(path, encoding='utf-8', errors='replace').read()
        if any(c and not re.search('[X?*]{2}', c) for c in re.findall(r'_code\s*=\s*"([^"]*)"', text)): out.append(f'{system}\t{name}')
open(sys.argv[2], 'wb').write(gzip.compress('\n'.join(out).encode(), 9, mtime=0))
print(len(out), 'files')
