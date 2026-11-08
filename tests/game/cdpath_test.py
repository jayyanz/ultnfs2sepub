#!/usr/bin/env python3
"""Data folders moved from the CD to the game folder (cdpath.cpp), in the emulator.

usage: cdpath_test.py ORIGINAL_EXE TEST_DLL

The DLL's patcher is run on the original exe; the game's INSTALL.WIN reader is replaced by "ret"
and its line table is filled with install lines as the reader leaves them. Then the patched call is
run, in four scenarios (disc in or not; the disc's data copied into
the game folder or not), with Windows' own files (Thumbs.db, desktop.ini, hidden or system files)
in some folders. Checked: which folder paths become ".\\...", that lines 0 and 1 and ".\\" lines are
untouched, that the critical-error mode is set while looking and restored, that registers are kept
and that a second run does nothing.
"""
import os, struct, sys
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', '..', 'tools'))
import emu_load as L
from unicorn.x86_const import *

orig, dll = sys.argv[1:3]

F = [('FILE.FSH', 0x20)]                     # a game file (0x20 archive); 0x02 hidden, 0x04 system
LINES = ['english', 'local', '.\\GameData\\Sim\\AI\\',
         'D:\\GameData\\Sim\\CarData\\', 'D:\\GameData\\DashHud\\pc\\', 'D:\\FeData\\pc\\movies\\',
         'D:\\GameData\\Sim\\AiCarDt\\Work\\', 'D:\\FeData\\pc\\text\\', 'D:\\FeData\\pc\\Art\\Slides\\',
         'D:\\GameData\\Audio\\pc\\', 'E:\\FeData\\pc\\art\\', '.\\FeData\\pc\\save\\']
# the disc (drive D: and E: here): folder -> files; the AiCarDt\Work folder is empty on the disc
DISC = {'D:\\GameData\\Sim\\CarData\\': F, 'D:\\GameData\\DashHud\\pc\\': F, 'D:\\FeData\\pc\\movies\\': F,
        'D:\\GameData\\Sim\\AiCarDt\\Work\\': [], 'D:\\FeData\\pc\\text\\': F, 'D:\\FeData\\pc\\Art\\Slides\\': F,
        'D:\\GameData\\Audio\\pc\\': F, 'E:\\FeData\\pc\\art\\': F}
# game folder after copying FEDATA and GAMEDATA from the disc, with Windows' own files in some folders
COPIED = {'.\\GameData\\Sim\\CarData\\': F, '.\\GameData\\DashHud\\pc\\': F + [('Thumbs.db', 0x26)],
          '.\\FeData\\pc\\movies\\': F, '.\\GameData\\Sim\\AiCarDt\\Work\\': [],
          '.\\FeData\\pc\\text\\': [('desktop.ini', 0x20)] + F,
          '.\\FeData\\pc\\Art\\Slides\\': F, '.\\GameData\\Audio\\pc\\': [('Thumbs.db', 0x20)] + F,
          '.\\FeData\\pc\\art\\': F}
# game folder of a minimum install (not copied): some folders exist with only Windows' own files
MINIMUM = {'.\\FeData\\pc\\text\\': [('Thumbs.db', 0x20)], '.\\FeData\\pc\\Art\\Slides\\': [('desktop.ini', 0x22)],
           '.\\GameData\\Audio\\pc\\': [('X.TMP', 0x22)], '.\\FeData\\pc\\movies\\': [],
           '.\\GameData\\Sim\\AiCarDt\\Work\\': []}

ALL_LOCAL = [l if not l[1:2] == ':' else '.' + l[2:] for l in LINES]
SCENARIOS = [
    # name, game folder, disc in, expected lines
    ('copied, no disc', COPIED, False, ALL_LOCAL),
    ('copied, disc in', COPIED, True, ALL_LOCAL),
    # copied, but the copy did not create the folders that are empty on the disc (seen in an 86Box test)
    ('copied, no empty dirs', {k: v for k, v in COPIED.items() if v}, False, ALL_LOCAL),
    ('copied, no empty dirs, disc in', {k: v for k, v in COPIED.items() if v}, True, ALL_LOCAL),
    ('not copied, disc in', MINIMUM, True,
     LINES[:6] + ['.\\GameData\\Sim\\AiCarDt\\Work\\'] + LINES[7:]),    # empty on the disc: nothing to lose
    # no disc and nothing copied: the game cannot run either way; with nothing on the CD drive, every
    # CD folder is pointed at the game folder
    ('not copied, no disc', MINIMUM, False, ALL_LOCAL),
]
STR = 0x07000000


def run(name, local, disc_in, want):
    e = None
    fds, looked, modes = {}, [], []
    fs = dict(local)
    if disc_in: fs.update(DISC)

    def cstr(p): return bytes(e.uc.mem_read(p, 300)).split(b'\0')[0]

    def put(fd, ent):
        e.uc.mem_write(fd, struct.pack('<I', ent[1]) + b'\0' * 40)           # dwFileAttributes
        e.uc.mem_write(fd + 44, ent[0].encode() + b'\0')                        # cFileName

    def find_first(pat, fd):
        p = cstr(pat).decode(); looked.append(p)
        assert p.endswith('*.*'), p
        d = p[:-3]
        if d[1:2] == ':' and not modes: raise RuntimeError('looked at the CD drive without SetErrorMode')
        if d not in fs: return 0xffffffff
        h = 0x500 + len(fds); fds[h] = [('.', 0x10), ('..', 0x10)] + list(fs[d])
        put(fd, fds[h].pop(0)); return h

    def find_next(h, fd):
        if not fds[h]: return 0
        put(fd, fds[h].pop(0)); return 1

    def get_attr(p):
        s = cstr(p).decode()
        assert not s.endswith('\\'), 'trailing backslash: ' + s
        return 0x10 if s + '\\' in fs else 0xffffffff

    def set_mode(m):
        modes.append(m); return 0x8000 if len(modes) == 1 else 0

    api = {'FindFirstFileA': (8, find_first), 'FindNextFileA': (8, find_next), 'FindClose': (4, lambda h: 1),
           'GetFileAttributesA': (4, get_attr), 'SetErrorMode': (4, set_mode),
           'lstrcmpiA': (8, lambda a, b: 0 if cstr(a).lower() == cstr(b).lower() else 1),
           'lstrlenA': (4, lambda p: len(cstr(p))),
           'lstrcpyA': (8, lambda d, s: (e.uc.mem_write(d, cstr(s) + b'\0'), d)[1]),
           'lstrcatA': (8, lambda d, s: (e.uc.mem_write(d + len(cstr(d)), cstr(s) + b'\0'), d)[1])}
    e = L.dll_build(orig, dll, api)
    assert L.dll_apply(e) == 1, 'DLL patcher refused the exe'
    assert e.uc.mem_read(0x42e7f1, 1) == b'\xe8'
    tgt = e.hook_target(0x42e7f1)
    e.uc.mem_write(0x4627f0, b'\xc3')                       # the game's reader: nothing to read here
    e.uc.mem_map(STR, 0x10000)
    for i, s in enumerate(LINES):
        e.uc.mem_write(STR + 0x100 * i, s.encode() + b'\0')
        e.w32(0x511234 + 4 * i, STR + 0x100 * i)
    ok = True
    for rep in (1, 2):
        regs = {r: 0x1111 * (k + 1) for k, r in enumerate((UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX,
                                                           UC_X86_REG_EDX, UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EBP))}
        n0 = len(looked)
        e.call(tgt, b'', regs)
        for r, v in regs.items():
            if e.uc.reg_read(r) != v: print(f'  {name}: register {r} changed'); ok = False
        got = [cstr(STR + 0x100 * i).decode() for i in range(len(LINES))]
        if got != want:
            ok = False
            for g, w in zip(got, want):
                if g != w: print(f'  {name}: got {g!r}, want {w!r}')
        if rep == 2 and len(looked) != n0: print(f'  {name}: second run looked again'); ok = False
    if modes != [1, 0x8000]: print(f'  {name}: error mode calls {modes}'); ok = False
    moved = sum(1 for a, b in zip(LINES, got) if a != b)
    print(f'{name:32s} {"ok" if ok else "FAIL"}: {moved} folders moved, {len(looked)} folder lookups')
    return ok


def main():
    ok = all([run(*s) for s in SCENARIOS])
    print('PASS' if ok else 'FAIL')
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
