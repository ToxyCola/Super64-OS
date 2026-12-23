#!/usr/bin/env python3
"""Add cheat support to gb64.  Usage: patch.py gb.n64 gb64.z64  (needs N64_INST)"""
import hashlib, os, subprocess, sys, tempfile

SOURCE = "954cca3fe3a5725f202c75317d705d25b24d01799b51010dcb39365fde8ae3a4"
STAGE = 0x120000
here = os.path.dirname(os.path.abspath(__file__))
tool = os.path.join(os.environ.get("N64_GCCPREFIX") or os.environ["N64_INST"], "bin", "mips64-elf-")

rom = bytearray(open(sys.argv[1], "rb").read())
if hashlib.sha256(rom).hexdigest() != SOURCE:
    sys.exit("Not the gb64 build this patch was made for")

with tempfile.TemporaryDirectory() as d:
    obj = os.path.join(d, "c.o")
    subprocess.check_call([tool + "gcc", "-c", "-march=vr4300", "-mabi=32", "-mno-abicalls", "-G0", "-o", obj, os.path.join(here, "cheats.S")])
    def section(name):
        out = os.path.join(d, name)
        subprocess.check_call([tool + "objcopy", "-O", "binary", "-j", "." + name, obj, out])
        return open(out, "rb").read()
    entry, stage = section("entry"), section("stage")

assert len(entry) == 64 and len(stage) <= 0x800, (len(entry), len(stage))
rom[0x1000:0x1040] = entry
rom += bytes(STAGE + 0x800 - len(rom))
rom[STAGE:STAGE + len(stage)] = stage


def checksum(rom):
    """The IPL3 checksum of a 6102 cartridge"""
    m = 0xFFFFFFFF
    t1 = t2 = t3 = t4 = t5 = t6 = 0xF8CA4DDC
    for i in range(0x1000, 0x101000, 4):
        d = int.from_bytes(rom[i:i + 4], "big")
        if (t6 + d) & m < t6:
            t4 = (t4 + 1) & m
        t6 = (t6 + d) & m
        t3 ^= d
        s = d & 0x1F
        r = ((d << s) | (d >> (32 - s))) & m if s else d
        t5 = (t5 + r) & m
        t2 ^= r if t2 > d else t6 ^ d
        t1 = (t1 + (t5 ^ d)) & m
    return ((t6 ^ t4 ^ t3) & m).to_bytes(4, "big") + ((t5 ^ t2 ^ t1) & m).to_bytes(4, "big")


rom[0x10:0x18] = checksum(rom)
open(sys.argv[2], "wb").write(rom)
