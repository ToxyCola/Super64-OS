#!/usr/bin/env python3
"""Turn the firmware's save type table (rom_info.c) into savetypes.txt, so the manager always agrees with it."""
import re, sys
N = dict(NONE=0, EEPROM_4KBIT=1, EEPROM_16KBIT=2, SRAM_256KBIT=3, SRAM_BANKED=4, SRAM_1MBIT=5, FLASHRAM_1MBIT=6, FLASHRAM_PKST2=7)
out = []
for m in re.finditer(r'^\s*MATCH_(\w+)\(([^,]+),\s*(?:(\d+),\s*)?SAVE_TYPE_(\w+)', open(sys.argv[1]).read(), re.M):
    kind, key, version, save = m.groups(); key = key.strip().strip('"')
    if kind == 'CHECK_CODE': key = key[2:].upper()
    if kind == 'ID_REGION_VERSION': key += version
    out.append(f"{ {'CHECK_CODE': 'C', 'ID': 'I', 'ID_REGION': 'R', 'ID_REGION_VERSION': 'V'}[kind] } {key} {N[save]}")
open(sys.argv[2], 'w').write('\n'.join(out) + '\n'); print(len(out), 'rules')
