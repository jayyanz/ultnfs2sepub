#!/usr/bin/env python3
"""Cockpit view clip area (clip.cpp), in the emulator.

usage: clip_test.py ORIGINAL_EXE TEST_DLL

The DLL's patcher is run on the original exe. The patched call must reach our entry, which runs
the game's own clip area routine with the same six arguments, then moves a top edge above the
screen down to y = 0. Compared with the game's routine run directly: the memory it writes,
registers, stack and the arguments popped; only the two top-edge copies may differ, and only when
the top edge was negative.
"""
import os, struct, sys
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', '..', 'tools'))
import emu_load as L
from unicorn.x86_const import *

orig, dll = sys.argv[1:3]
api = {'GetFileAttributesA': (4, lambda p: 0xffffffff), 'FindFirstFileA': (8, lambda *a: 0xffffffff),
       'SetErrorMode': (4, lambda m: 0)}
e = L.dll_build(orig, dll, api)
assert L.dll_apply(e) == 1, 'patcher failed'
site = 0x47edfa
entry = e.hook_target(site)
assert entry != 0x431f50, 'clip area call not patched'
REGS = (UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EBP)
f32 = lambda v: struct.unpack('<I', struct.pack('<f', v))[0]


def run(fn, args):
    e.uc.mem_write(0x4efbb0, b'\x5a' * 0x40)
    e.uc.mem_write(0x4edac0, b'\x77' * 0x1900)
    for i, r in enumerate(REGS): e.uc.reg_write(r, 0x1000 * (i + 1) + 7)
    sp = e.call(fn, struct.pack('<6I', *args))
    regs = [e.uc.reg_read(r) for r in REGS]
    return (bytes(e.uc.mem_read(0x4efbb0, 0x40)), bytes(e.uc.mem_read(0x4edac0, 0x1900)), regs,
            e.uc.reg_read(UC_X86_REG_ESP) - sp)


cases = [('cockpit view, top above the screen', (0.0, -40.0, 640.0, 440.0, 1.0, 1.0), True),
         ('bumper view', (0.0, 0.0, 640.0, 480.0, 1.0, 1.0), False),
         ('rear-view mirror', (486.0, 40.0, 636.0, 110.0, 1.0, 1.0), False),
         ('top -0.0', (0.0, -0.0, 640.0, 480.0, 1.0, 1.0), False),
         ('top just above the screen', (0.0, -0.5, 640.0, 480.0, 1.0, 1.0), True)]
fails = 0
for name, a, moved in cases:
    args = [f32(v) for v in a]
    g0, t0, r0, pop0 = run(0x431f50, args)
    g1, t1, r1, pop1 = run(entry, args)
    want = bytearray(g0)
    if moved:
        for off in (0x14, 0x30): want[off:off + 4] = b'\0\0\0\0'      # 0x4efbc4, 0x4efbe0
    ok = bytes(want) == g1 and t0 == t1 and r0 == r1 and pop0 == pop1 == 4 + 0x18
    top = struct.unpack('<f', g1[0x14:0x18])[0]
    print('%-36s top edge %6.1f -> %6.1f: %s' % (name, a[1], top, 'ok' if ok else 'FAIL'))
    fails += not ok
print('PASS' if not fails else 'FAIL')
sys.exit(1 if fails else 0)
