#!/usr/bin/env python3
"""Wheel and effect sprites kept at their shape at wide views (wide.cpp), in the emulator.

usage: fx_test.py ORIGINAL_EXE TEST_DLL

The DLL's patcher (test export ult_test_fx, which also sets the view's Hor+ factor) is run on the original
exe. The game's two sprite builders, 0x433060 (smoke, gravel, snow, grass) and 0x432df0 (mud), are run
directly and through the patched calls with the same effect, render list item and registers. At 4:3
(factor 1) the item is identical; at wide shapes only the four corners' x differ, each moved towards the
effect's screen centre (float at +0x38) by the factor (to within one pixel of rounding); the y values and
every other byte of the item, and the registers, are the game's.
"""
import os, random, struct, sys
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', '..', 'tools'))
import emu_load as L
from unicorn.x86_const import *

orig, dll = sys.argv[1:3]
e = L.dll_build(orig, dll)
SCR = 0x31000000
e.uc.mem_map(SCR, 0x10000)
FX, ITEM = SCR, SCR + 0x1000
REGS = (UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EBP)
fails = 0


def set_k(k16):
    e.call(e.syms['ult_test_fx'], struct.pack('<I', k16))
    return e.uc.reg_read(UC_X86_REG_EAX)


if set_k(0x10000) != 8:
    print('patcher did not hook all 8 sprite calls: FAIL'); sys.exit(1)
sprite, mud = e.hook_target(0x4321c2), e.hook_target(0x43238e)
same = all(e.hook_target(s) == sprite for s in (0x43225c, 0x43240d, 0x43248f, 0x432533, 0x4325bb, 0x432643))
ok = sprite >= L.DLL_BASE and mud >= L.DLL_BASE and same
print('sites patched (7 sprite, 1 mud): %s' % ('ok' if ok else 'FAIL'))
fails += not ok

rnd = random.Random(16)


def run(fn, fx, size, zoom):
    e.w32(0x4d8a40, 600 if zoom else 320)          # integer projection scale: over 500 is the zoom path
    e.w32(0x4efff4, 0x00c00000)
    e.uc.mem_write(0x4f0054, b'\0\0')
    e.uc.mem_write(FX, fx)
    e.uc.mem_write(ITEM, b'\x5a' * 0x120)
    regs = {UC_X86_REG_EAX: FX, UC_X86_REG_EDX: ITEM, UC_X86_REG_EBX: size, UC_X86_REG_ECX: 0x11,
            UC_X86_REG_ESI: 0x33, UC_X86_REG_EDI: 0x44, UC_X86_REG_EBP: 0x55}
    sp = e.call(fn, b'', regs)
    return bytes(e.uc.mem_read(ITEM, 0x120)), [e.uc.reg_read(r) for r in REGS], e.uc.reg_read(UC_X86_REG_ESP) - sp


for game, ours, what in ((0x433060, sprite, 'smoke, gravel, snow, grass'), (0x432df0, mud, 'mud')):
    for k16, name in ((0x10000, '4:3'), (49152, '16:9'), (24576, '32:9')):
        set_k(k16)
        bad = 0
        for case in range(300):
            cx, cy = rnd.uniform(-100, 740), rnd.uniform(-50, 530)
            fx = bytearray(0x40)
            struct.pack_into('<I', fx, 8, rnd.randint(0, 0xffff))                 # angle
            struct.pack_into('<i', fx, 0x30, rnd.randint(0x10000, 400 << 16))     # depth
            struct.pack_into('<ff', fx, 0x38, cx, cy)
            size = rnd.randint(8, 0x60)
            zoom = case % 5 == 0
            g, gr, gp = run(game, bytes(fx), size, zoom)
            o, orr, op = run(ours, bytes(fx), size, zoom)
            ok = gr == orr and gp == op
            for off in range(0, 0x120, 4):
                gv, ov = struct.unpack_from('<i', g, off)[0], struct.unpack_from('<i', o, off)[0]
                if off in (0xec, 0xf4, 0xfc, 0x104):
                    want = cx + (gv - cx) * k16 / 65536.0
                    ok &= abs(ov - want) <= 1.0
                else:
                    ok &= gv == ov
            bad += not ok
        print('%-27s at %-5s 300 cases: %s' % (what, name, 'ok' if not bad else 'FAIL (%d)' % bad))
        fails += bad != 0

print('PASS' if not fails else 'FAIL')
sys.exit(1 if fails else 0)
