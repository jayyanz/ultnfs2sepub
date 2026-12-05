#!/usr/bin/env python3
"""DrawDistance (world.cpp), in the emulator.

usage: distance_test.py ORIGINAL_EXE TEST_DLL

A made-up straight track of 120 blocks 32 units apart, the camera in block 50 (slot 5), with EA's neighbour
list (the block, then the next and previous 15 in turn, -1 after). Through the DLL's test export:
- DrawDistance=1.0: the game's list and camera values are passed on untouched;
- 2.0, one-player main view: EA's list first, unchanged, then the blocks 16 to 32 along the track each way in
  turn (within 1,048 units of the block's centre), each once; the distance (+0xa8) doubled, the polygon budget
  (+0xb4) times four, the wanted count (+0xb8) the whole list; all three put back after the call;
- 1.5: the distance and budget scaled by 1.5 and 2.25;
- the mirror at MirrorDistance=1.0 and split screen: untouched at 2.0;
- MirrorDistance (the mirror camera: 100 units, 250 polygons, 6 wanted): 5.0 multiplies the distance and budget
  (500 units, 6,250) and leaves the wanted count; 10.0 with DrawDistance 2.0 gives 1,000 units, with 1.0 is held
  to the main view's 500; at night (view step 2) to 0.4 times it; the values put back after the call;
- the mirror cars' distance (150 units): times MirrorDistance, held to the main view's;
- the AI cars' limits: 50 track nodes and 200 units times the setting in one player, the game's in split screen.
The block renderer's call (0x44672a) goes to the DLL.
"""
import os, struct, sys
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', '..', 'tools'))
import emu_load as L
from unicorn.x86_const import *

orig, dll = sys.argv[1:3]
K32 = 0x7b000000                       # a stand-in kernel32 handle (the render pool's block comes from VirtualAlloc)
holder = []
def cstr(a):
    b = bytes(holder[0].uc.mem_read(a, 64)); return b[:b.index(b'\0')].decode()
def get_proc(h, a):
    em = holder[0]
    if h != K32 or cstr(a) != 'VirtualAlloc': return 0
    def valloc(addr, size, typ, prot):
        em.uc.mem_map(0x7c000000, (size + 0xffff) & ~0xffff); return 0x7c000000
    return em.add_stub('VirtualAlloc (by name)', 16, valloc)
e = L.dll_build(orig, dll, {'GetModuleHandleA': (4, lambda a: K32 if cstr(a).lower() == 'kernel32.dll' else 0),
                            'GetProcAddress': (8, get_proc)})
holder.append(e)
MEM = 0x32000000
e.uc.mem_map(MEM, 0x40000)
TRK, CAM, CEN, LIST, VIEW = MEM, MEM + 0x10000, MEM + 0x12000, MEM + 0x14000, MEM + 0x15000
N, B, SLOT = 120, 50, 5
fails = 0

def apply(dd, split=0, md=100, step=0):
    e.w32(0x50ffd8, split); e.w32(0x50f570, step)
    e.call(e.syms['ult_test_world'], struct.pack('<II', 0x10000, (dd << 8) | (md << 16)))
    return e.uc.reg_read(UC_X86_REG_EAX)

def setup(mirror=False):
    e.w32(0x50f5dc, TRK); e.w32(0x50f57c, CAM); e.w32(0x4d74a4, CEN); e.w32(0x50f5d8, N - 1)
    e.uc.mem_write(TRK, b'\0' * 0x400)
    e.uc.mem_write(TRK + 2 * SLOT, struct.pack('<h', B))
    for i in range(N):
        e.uc.mem_write(CEN + 12 * i, struct.pack('<iii', 0, 0, (32 * i) << 16))
    ea = [B] + [x for k in range(1, 16) for x in (B + k, B - k)]
    e.uc.mem_write(LIST, struct.pack('<100h', *(ea + [-1] * (100 - len(ea)))))
    cam = bytearray(0xc0)
    struct.pack_into('<i', cam, 0x8c, SLOT)
    if mirror:
        struct.pack_into('<iii', cam, 0xa8, 100 << 16, 40 << 16, 80 << 16)
        struct.pack_into('<ii', cam, 0xb4, 250, 6)
    else:
        struct.pack_into('<iii', cam, 0xa8, 500 << 16, 110 << 16, 150 << 16)
        struct.pack_into('<ii', cam, 0xb4, 700, 24)
    e.uc.mem_write(CAM, bytes(cam))
    return ea

def cam_vals():
    return struct.unpack('<i', bytes(e.uc.mem_read(CAM + 0xa8, 4)))[0], *struct.unpack('<ii', bytes(e.uc.mem_read(CAM + 0xb4, 8)))

def run(viewtype):
    e.w32(VIEW, viewtype)
    e.call(e.syms['ult_test_dd'], struct.pack('<III', 0, VIEW, LIST))
    ptr = e.uc.reg_read(UC_X86_REG_EAX)
    lst = list(struct.unpack('<100h', bytes(e.uc.mem_read(ptr, 200))))
    during = cam_vals()
    e.call(e.syms['ult_test_dd'], struct.pack('<III', 1, VIEW, LIST))
    return ptr, lst, during, cam_vals()

def check(name, ok):
    global fails
    print('%-62s %s' % (name, 'ok' if ok else 'FAIL'))
    fails += not ok

if apply(100) != 1:
    print('patcher did not apply every site: FAIL'); sys.exit(1)
check('block renderer call goes to the DLL', e.hook_target(0x44672a) >= L.DLL_BASE)
ea = setup()
base = (500 << 16, 700, 24)
ptr, lst, during, after = run(0)
check('DrawDistance=1.0: the game\'s list and values', ptr == LIST and during == base and after == base)

apply(200); ea = setup()
ptr, lst, during, after = run(0)
want = ea + [x for k in range(16, 33) for x in (B + k, B - k)]
got = [x for x in lst if x != -1]
check('2.0: EA\'s list first, then 16 to 32 blocks each way in turn', ptr != LIST and got == want and lst[:len(want)] == want
      and all(x == -1 for x in lst[len(want):]))
check('2.0: distance x2, budget x4, wanted count the whole list', during == (1000 << 16, 2800, len(want)))
check('2.0: the game\'s values back after the call', after == base)
check('2.0: the game\'s own list untouched', list(struct.unpack('<100h', bytes(e.uc.mem_read(LIST, 200))))[:len(ea)] == ea)

apply(150); setup()
ptr, lst, during, after = run(0)
check('1.5: distance x1.5, budget x2.25', during[:2] == (750 << 16, 1575) and after == base)

apply(200); setup()
ptr, lst, during, after = run(1)
check('2.0, mirror view: the game\'s list and values', ptr == LIST and during == base and after == base)
apply(200, split=1); setup()
ptr, lst, during, after = run(0)
check('2.0, split screen: the game\'s list and values', ptr == LIST and during == base and after == base)

mbase = (100 << 16, 250, 6)
for md, dd, step, units, name in ((500, 200, 0, 500, '5.0'), (1000, 200, 0, 1000, '10.0, DrawDistance 2.0'),
                                 (1000, 100, 0, 500, '10.0, DrawDistance 1.0: held to 500'),
                                 (1000, 200, 2, 400, '10.0 at night (step 2): held to 400')):
    apply(dd, md=md, step=step); setup(mirror=True)
    ptr, lst, during, after = run(1)
    check('mirror %s: %d units, budget x%.2f, wanted 6, back after' % (name, units, (units / 100) ** 2),
          during == (units << 16, 250 * units * units // 10000, 6) and after == mbase)
apply(200, md=500, split=1); setup(mirror=True)
ptr, lst, during, after = run(1)
check('mirror 5.0, split screen: the game\'s', ptr == LIST and during == mbase)
apply(200, md=500, step=0); setup()
ptr, lst, during, after = run(0)
check('mirror 5.0: the main view as at 2.0', during == (1000 << 16, 2800, len(want)))
e.w32(0x50f570, 0)

def mcars(dd, md, step=0):
    apply(dd, md=md, step=step)
    e.call(e.syms['ult_test_dd'], struct.pack('<III', 2, 0, 0))
    return struct.unpack('<I', bytes(e.uc.mem_read(0x46ad9c, 4)))[0] >> 16
check('mirror cars: 150 at 1.0, 750 at 5.0, 1000 at 10.0 (2.0), 500 at 10.0 (1.0)',
      (mcars(200, 100), mcars(200, 500), mcars(200, 1000), mcars(100, 1000)) == (150, 750, 1000, 500))
check('mirror cars at night, 10.0 and 2.0: 400', mcars(200, 1000, 2) == 400)
e.w32(0x50f570, 0)

def cars(dd, split):
    apply(dd, split)
    e.call(e.syms['ult_test_dd'], struct.pack('<III', 2, 0, 0))
    return bytes(e.uc.mem_read(0x46ae9a, 3)), struct.unpack('<I', bytes(e.uc.mem_read(0x46ad1c, 4)))[0]
check('cars at 2.0: 100 track nodes, 400 units', cars(200, 0) == (b'\x83\xf8\x64', 0x1900000))
check('cars at 1.5: 75 track nodes, 300 units', cars(150, 0) == (b'\x83\xf8\x4b', 0x12c0000))
check('cars at 2.0, split screen: the game\'s 50 and 200', cars(200, 1) == (b'\x83\xf8\x32', 0xc80000))
check('cars at 1.0: the game\'s 50 and 200', cars(100, 0) == (b'\x83\xf8\x32', 0xc80000))
print('PASS' if not fails else 'FAIL')
