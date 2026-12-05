#!/usr/bin/env python3
"""Edge tests widened to the picture shown, TrackDetail and the render pool size (world.cpp), in the emulator.

usage: edge_test.py ORIGINAL_EXE TEST_DLL

The DLL's own patcher (test export ult_test_world, which also sets the view's width factor) is run on
the original exe. Track blocks: the patched call must reach our entry, which runs the game's own corner
transform (0x47e9b0) with the same registers and corner buffer; compared with the game's routine run
directly, the result is identical at 4:3 (factor 1) and differs only in the four corners' camera-space x,
multiplied by the factor, at wide shapes. Cars: each of the two replaced stores of a car's sideways
camera-space axes writes the value times the factor (exactly the value at 4:3), with every other register
and the bytes around it kept. Track level of detail: through our
entry the game's own choice with TrackDetail off; high (2) at every distance with it on, except the
mirror (its own choice kept); registers kept. Render pool: the race set-up's allocation returns a 2.8 MB
block from Windows (VirtualAlloc) and writes that size as the limit; the race end's free leaves it alone.
"""
import os, random, struct, sys
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', '..', 'tools'))
import emu_load as L
from unicorn.x86_const import *

orig, dll = sys.argv[1:3]
K32 = 0x7b000000                       # a stand-in kernel32 handle: the render pool's block comes from VirtualAlloc
holder = []
def cstr(a):
    b = bytes(holder[0].uc.mem_read(a, 64)); return b[:b.index(b'\0')].decode()
def get_module(a):
    return K32 if cstr(a).lower() == 'kernel32.dll' else 0
def get_proc(h, a):
    em = holder[0]
    if h != K32 or cstr(a) != 'VirtualAlloc': return 0
    def valloc(addr, size, typ, prot):
        base = 0x7c000000; n = (size + 0xffff) & ~0xffff
        em.uc.mem_map(base, n); return base
    return em.add_stub('VirtualAlloc (by name)', 16, valloc)
e = L.dll_build(orig, dll, {'GetModuleHandleA': (4, get_module), 'GetProcAddress': (8, get_proc)})
holder.append(e)
SCR = 0x31000000
e.uc.mem_map(SCR, 0x10000)
REGS = (UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EBP)


def set_factor(e16, settings=0):
    e.call(e.syms['ult_test_world'], struct.pack('<II', e16, settings))
    return e.uc.reg_read(UC_X86_REG_EAX)


fails = 0
if set_factor(0x10000) != 1:
    print('patcher did not apply both sites: FAIL'); sys.exit(1)
corners = e.hook_target(0x445fdb)
carx = e.hook_target(0x46afa3)
cary = e.hook_target(0x46afe7)
ok = corners != 0x47e9b0 and carx >= L.DLL_BASE and cary >= L.DLL_BASE and bytes(e.uc.mem_read(0x46afa8, 1)) == b'\x90' \
     and bytes(e.uc.mem_read(0x46afec, 1)) == b'\x90'
print('sites patched (block corners, car x): %s' % ('ok' if ok else 'FAIL'))
fails += not ok

MAT, VEC, PTS, OUT = SCR, SCR + 0x100, SCR + 0x200, SCR + 0x1000
rnd = random.Random(8)


def corners_run(fn, mat, vec, pts):
    e.uc.mem_write(MAT, struct.pack('<9i', *mat))
    e.uc.mem_write(VEC, struct.pack('<3i', *vec))
    e.uc.mem_write(PTS, b''.join(struct.pack('<3i', *p) for p in pts))
    e.uc.mem_write(OUT, b'\x5a' * 0x100)
    regs = {UC_X86_REG_EAX: MAT, UC_X86_REG_EDX: VEC, UC_X86_REG_ECX: PTS, UC_X86_REG_EBX: 4,
            UC_X86_REG_ESI: 0x1234, UC_X86_REG_EDI: 0x5678, UC_X86_REG_EBP: 0x9abc}
    sp = e.call(fn, struct.pack('<I', OUT), regs)
    return (bytes(e.uc.mem_read(OUT, 0x100)), [e.uc.reg_read(r) for r in REGS],
            e.uc.reg_read(UC_X86_REG_ESP) - sp)


for e16, name in ((0x10000, '4:3'), (49152, '16:9'), (24576, '32:9'), (17204, '32:9, field of view 110')):
    set_factor(e16)
    bad = 0
    for case in range(200):
        one = 0x10000
        mat = [rnd.randint(-one, one) for _ in range(9)]
        vec = [rnd.randint(-2000, 2000) << 16 for _ in range(3)]
        pts = [[rnd.randint(-1500, 1500) << 16, rnd.randint(-50, 50) << 16, rnd.randint(-1500, 1500) << 16] for _ in range(4)]
        g, gr, gpop = corners_run(0x47e9b0, mat, vec, pts)
        o, orr, opop = corners_run(corners, mat, vec, pts)
        want = bytearray(g)
        for i in range(4):
            x = struct.unpack_from('<i', g, 0x30 * i)[0]
            if e16 < 0x10000: x = (x * e16) >> 16
            struct.pack_into('<i', want, 0x30 * i, x)
        if bytes(want) != o or gr != orr or gpop != opop or gpop != 8:
            bad += 1
    print('block corners at %-24s 200 cases: %s' % (name, 'ok' if not bad else 'FAIL (%d)' % bad))
    fails += bad != 0

for (site, off), e16, name in [((s_, o_), f_, n_) for s_, o_ in ((carx, 4), (cary, 8)) for f_, n_ in ((0x10000, '4:3'), (24576, '32:9'))]:
    set_factor(e16)
    bad = 0
    for case in range(200):
        x = rnd.randint(-0x7fffffff, 0x7fffffff)
        slot = rnd.randint(0, 15) * 0x20
        B = 0x511418 + slot                                   # +0x51141c, the car's x, in the middle
        e.uc.mem_write(B, b'\xa5' * 16)
        regs = {UC_X86_REG_EAX: x & 0xffffffff, UC_X86_REG_EBX: slot, UC_X86_REG_ECX: 0x11, UC_X86_REG_EDX: 0x22,
                UC_X86_REG_ESI: 0x33, UC_X86_REG_EDI: 0x44, UC_X86_REG_EBP: 0x55}
        sp = e.call(site, b'', regs)
        mem = bytes(e.uc.mem_read(B, 16))
        got = struct.unpack('<i', mem[off:off + 4])[0]
        want = x if e16 >= 0x10000 else (x * e16) >> 16
        want = ((want + 0x80000000) & 0xffffffff) - 0x80000000
        keep = [e.uc.reg_read(r) for r in REGS[1:]] == [slot, 0x11, 0x22, 0x33, 0x44, 0x55]
        around = mem[:off] == b'\xa5' * off and mem[off + 4:] == b'\xa5' * (12 - off)
        if got != want or not keep or not around or e.uc.reg_read(UC_X86_REG_ESP) != sp + 4:
            bad += 1
    print('car %s at %-29s 200 cases: %s' % ('+0x51141c' if off == 4 else '+0x511420', name, 'ok' if not bad else 'FAIL (%d)' % bad))
    fails += bad != 0

lod1, lod2 = e.hook_target(0x44605b), e.hook_target(0x4460be)
ok = lod1 == lod2 and lod1 != 0x447b80
CAM, VIEW = SCR + 0x2000, SCR + 0x2100
e.uc.mem_write(CAM, b'\0' * 0xc0)
e.w32(CAM + 0xac, 110 << 16); e.w32(CAM + 0xb0, 150 << 16)
e.w32(0x50f57c, CAM)
d2 = lambda u: (((u << 16) >> 12) ** 2) >> 6               # the game's squared distance for u units
for settings, name in ((0, 'TrackDetail=0'), (1, 'TrackDetail=1'), (4, 'MirrorDetail=1'), (5, 'both =1')):
    set_factor(0x10000, settings)
    bad = 0
    for view in (0, 1):
        e.w32(VIEW, view)
        for u in (0, 50, 109, 110, 111, 130, 150, 151, 300, 499):
            def run(fn):
                regs = {UC_X86_REG_EAX: VIEW, UC_X86_REG_EDX: d2(u), UC_X86_REG_ECX: 0x77, UC_X86_REG_EBX: 0x88,
                        UC_X86_REG_ESI: 0x99, UC_X86_REG_EDI: 0xaa, UC_X86_REG_EBP: 0xbb}
                sp = e.call(fn, b'', regs)
                return [e.uc.reg_read(r) for r in REGS], e.uc.reg_read(UC_X86_REG_ESP) - sp
            g, gs = run(0x447b80)
            o, os_ = run(lod1)
            want = list(g)
            if view == 1 and settings & 4:          # MirrorDetail=1: the game's main view rule, TrackDetail as there
                e.w32(VIEW, 0); want[0] = run(0x447b80)[0][0]; e.w32(VIEW, 1)
            if settings & 1 and (view != 1 or settings & 4): want[0] = 2
            if want != o or gs != os_: bad += 1
    print('track level of detail, %-14s main view and mirror: %s' % (name, 'ok' if not bad and ok else 'FAIL (%d)' % bad))
    fails += bad != 0 or not ok

# render pool: the race set-up's allocation (0x46e3e6) gets a 2.8 MB block from Windows and that size as the
# limit, registers other than eax kept; the race end's free (0x46db68) leaves that block alone
alloc = e.hook_target(0x46e3e6); free_ = e.hook_target(0x46db68)
ok = alloc >= L.DLL_BASE and free_ >= L.DLL_BASE
regs = {UC_X86_REG_EAX: 0x520094, UC_X86_REG_EBX: 0x11, UC_X86_REG_ECX: 0x22, UC_X86_REG_EDX: 0x33, UC_X86_REG_ESI: 0x44, UC_X86_REG_EDI: 0x55}
e.w32(0x520094, 0)
e.call(alloc, b'', regs)
blk = e.uc.reg_read(UC_X86_REG_EAX)
ok = ok and blk == 0x7c000000 and e.r32(0x520094) == 4 * 0xaf000 and \
     [e.uc.reg_read(r) for r in (UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_ESI, UC_X86_REG_EDI)] == [0x11, 0x22, 0x33, 0x44, 0x55]
e.uc.mem_write(blk, b'\x5a' * 16)
e.call(free_, b'', {UC_X86_REG_EAX: blk, UC_X86_REG_EDX: 0})   # ours: straight back (the game's free never runs)
ok = ok and bytes(e.uc.mem_read(blk, 16)) == b'\x5a' * 16
print('render pool 2.8 MB from Windows, kept across races: %s' % ('ok' if ok else 'FAIL'))
fails += not ok

# road markings: the per-frame table of marking lists (one per block) holds 127, not the game's 10. The store at
# 0x45a4a3..0x45a4d8 run for counts 0 to 133: lists 0 to 126 stored in our table (first and last), the count
# stepped and the last quad's link cleared; from 127 nothing stored and the count kept; the game's own table untouched. The flush's two loads
# (0x45a2a0, 0x45a2a8) read the same table.
tbl = struct.unpack('<I', bytes(e.uc.mem_read(0x45a4b7, 4)))[0]
ok = tbl >= L.DLL_BASE and struct.unpack('<I', bytes(e.uc.mem_read(0x45a4c4, 4)))[0] == tbl + 4 \
     and struct.unpack('<I', bytes(e.uc.mem_read(0x45a2ab, 4)))[0] == tbl and struct.unpack('<I', bytes(e.uc.mem_read(0x45a2a3, 4)))[0] == tbl + 4 \
     and bytes(e.uc.mem_read(0x45a4a9, 3)) == b'\x83\xfe\x7f'
game_tbl = bytes(e.uc.mem_read(0x510814, 80))
for k in range(134):
    e.w32(0x510868, k); e.w32(0x51086c, SCR + 0x1000 + 4 * k); e.w32(0x510864, SCR + 0x2000 + 4 * k)
    e.uc.emu_start(0x45a4a3, 0x45a4d8)
    cnt = e.r32(0x510868)
    if k < 127:
        ok = ok and cnt == k + 1 and e.r32(tbl + 8 * k) == SCR + 0x1000 + 4 * k and e.r32(tbl + 8 * k + 4) == SCR + 0x2000 + 4 * k
    else:
        ok = ok and cnt == k
ok = ok and bytes(e.uc.mem_read(0x510814, 80)) == game_tbl
print('road markings: lists for 127 blocks a frame (game: 10): %s' % ('ok' if ok else 'FAIL'))
fails += not ok

# cars and objects into the render list (0x46f550 at 0x46b71e, 0x46f670 at 0x43215d): through our entries the
# game's 45 degree test sees x times the width factor. Run against the game's routines with the same points,
# arguments and list tables: at 4:3 identical (result, lists, registers kept); at 32:9 a point between 45 degrees
# and the picture's edge goes in, one past the edge stays out, and with the flag 0 (0x46f550) nothing is tested.
TB1, TB2 = SCR + 0x4000, SCR + 0x8000
e.w32(0x53eccc, TB1); e.w32(0x53ecd0, TB2)
def obj_run(fn, pts, stack):
    e.uc.mem_write(TB1, b'\0' * 0x1400); e.uc.mem_write(TB2, b'\0' * 0x1400)
    for k, (x, z) in enumerate(pts):
        e.uc.mem_write(SCR + 0x100 + 0x40 * k, struct.pack('<iiiI', x, 0, z, 0))
    regs = {UC_X86_REG_EAX: SCR + 0x100, UC_X86_REG_EDX: SCR + 0x140, UC_X86_REG_EBX: SCR + 0x180, UC_X86_REG_ECX: SCR + 0x1c0,
            UC_X86_REG_ESI: 0x1111, UC_X86_REG_EDI: 0x2222, UC_X86_REG_EBP: 0x3333}
    sp = e.call(fn, stack, regs)
    return (e.uc.reg_read(UC_X86_REG_EAX), e.uc.reg_read(UC_X86_REG_ESP) - sp, bytes(e.uc.mem_read(TB1, 0x1400)) + bytes(e.uc.mem_read(TB2, 0x1400)),
            [e.uc.reg_read(r) for r in (UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EBP)])
o1, o2 = e.hook_target(0x46b71e), e.hook_target(0x43215d)
ok = o1 >= L.DLL_BASE and o2 >= L.DLL_BASE
rnd = random.Random(8)
for e16, name in ((0x10000, '4:3'), (24576, '32:9')):
    set_factor(e16)
    bad = 0
    for case in range(300):
        z = rnd.randint(0x20000, 0x300000)
        pts = [(rnd.choice((-1, 1)) * rnd.randint(0, 4 * z), z + rnd.randint(-0x10000, 0x10000)) for _ in range(4)]
        if case % 3 == 0: pts = [pts[0]] * 4                     # one point, as the game's calls pass
        for fn_ours, fn_game, stack in ((o1, 0x46f550, struct.pack('<IIII', 0xa0000, SCR + 0x200, SCR + 0x204, 1)),
                                        (o1, 0x46f550, struct.pack('<IIII', 0xa0000, SCR + 0x200, SCR + 0x204, 0)),
                                        (o2, 0x46f670, struct.pack('<II', 0xb8000, SCR + 0x208))):
            got = obj_run(fn_ours, pts, stack)
            if e16 == 0x10000:
                want = obj_run(fn_game, pts, stack)
                if got != want: bad += 1
            else:
                flag = fn_game == 0x46f670 or stack[12:16] == b'\1\0\0\0'
                vis = (not flag) or any(abs(x * e16 >> 16) <= zz for x, zz in pts)
                g0 = obj_run(fn_game, [(0, zz) for _, zz in pts], stack)   # the same object straight ahead, as the game puts it in
                if (got[0] != 0) != vis or got[3] != [0x1111, 0x2222, 0x3333] or got[1] != g0[1] or (vis and got[:3] != g0[:3]):
                    bad += 1
    print('cars and objects into the render list at %-6s 900 cases: %s' % (name, 'ok' if not bad else 'FAIL (%d)' % bad))
    fails += bad != 0
fails += not ok

# polygon lists into the render list (0x46f780, entry replaced): at 32:9 our routine gives exactly the buckets
# and links the game's gives for the same list with every corner's x already multiplied by the factor (x is
# used only in the test), run through the game's own routine at 4:3; with the test flag 0, and at 4:3, the game's
# routine runs.
NODES, VERTS = SCR + 0xa000, SCR + 0xc000
def list_build(n, pts, xmul=None):
    for i in range(n):
        node = NODES + 0x20 * i
        e.w32(node, NODES + 0x20 * (i + 1) if i + 1 < n else 0)
        for k in range(4):
            x, z, sh = pts[i][k]
            if xmul is not None: x = (x * xmul) >> 16
            va = VERTS + 0x40 * (4 * i + k)
            e.uc.mem_write(va, struct.pack('<iiiI', x, 0, z, sh))
            e.w32(node + 0xc + 4 * k, va)
def list_run(fn, depth, flag):
    e.uc.mem_write(TB1, b'\0' * 0x1400); e.uc.mem_write(TB2, b'\0' * 0x1400)
    regs = {UC_X86_REG_EAX: 0x77, UC_X86_REG_EBX: 0x11, UC_X86_REG_ECX: 0x22, UC_X86_REG_EDX: 0x33, UC_X86_REG_ESI: 0x44, UC_X86_REG_EDI: 0x55, UC_X86_REG_EBP: 0x66}
    sp = e.call(fn, struct.pack('<IIII', NODES, 0, depth, flag), regs)
    return (bytes(e.uc.mem_read(TB1, 0x1400)) + bytes(e.uc.mem_read(TB2, 0x1400)) + bytes(e.uc.mem_read(NODES, 0x20 * 40)),
            [e.uc.reg_read(r) for r in (UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EBP)],
            e.uc.reg_read(UC_X86_REG_ESP) - sp)
ok = bytes(e.uc.mem_read(0x46f780, 1)) == b'\xe9'
for e16, name in ((0x10000, '4:3'), (24576, '32:9')):
    set_factor(e16)
    bad = 0
    for case in range(120):
        n = rnd.randint(1, 40)
        pts = []
        for i in range(n):
            z = rnd.randint(-0x40000, 0x2000000)
            pts.append([(rnd.choice((-1, 1)) * rnd.randint(0, 4 * abs(z) + 1), z + rnd.randint(-0x20000, 0x20000), rnd.choice((0, 0, 1, 2)) << 16) for _ in range(4)])
        depth, flag = rnd.choice((0x40000, 0xa0000, 0x200000)), rnd.choice((0, 1, 1))
        list_build(n, pts); got = list_run(0x46f780, depth, flag)
        # the game's own routine (at 4:3 our entry runs its five pushes and goes on into it) with x pre-multiplied
        set_factor(0x10000); list_build(n, pts, e16); want = list_run(0x46f780, depth, flag); set_factor(e16)
        if got[0][:0x2800] != want[0][:0x2800] or got[1] != want[1] or got[2] != want[2]: bad += 1
        # links compared node by node (the node memory holds the next pointers)
        if got[0][0x2800:] != want[0][0x2800:]: bad += 1
    print('polygon lists into the render list at %-6s 120 lists: %s' % (name, 'ok' if not bad else 'FAIL (%d)' % bad))
    fails += bad != 0
fails += not ok

print('PASS' if not fails else 'FAIL')
sys.exit(1 if fails else 0)
