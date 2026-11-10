#!/usr/bin/env python3
"""Night driving (night.cpp), in the emulator.

usage: night_test.py ORIGINAL_EXE TEST_DLL [SOFTWARE_EXE]

The DLL's patcher is run on the original exe; the horizon file loader is replaced by a plain return.
The game's second set of Glide fog pointers is pointed at stand-ins that record what the driver
would receive. Then, through our hooks and the game's own fog code (race set-up 0x42b284 and the
per-frame choice 0x427690):
  - a day race (N not held): nothing of ours is installed and nothing in the game's data changes;
  - a night race: the night check installs our fog functions and the black sky; race set-up sets
    the shortest view distance (the game's own routine applies it) and turns the horizon display
    off; the game's fog calls reach the driver as table fog, the night table and colour 10, 10, 10;
  - race end: the game's pointers, its own current table and colour, the view distance and the
    horizon display are back as they were;
  - a day race after a night race: nothing installed;
  - replays: a replay of a night race is night without N, a replay of a day race is day unless N is
    held;
  - race end from the race teardown: a split screen night race (no cockpit unload) is ended there,
    and a one-player night race ended there and again by the cockpit unload is restored once.
With SOFTWARE_EXE (NFS2SEN.EXE), and where the analysis tool tools/fog_tables.py is present (not in
the public repository), the DLL's night table is also checked against the table built from the
software version's own night curve.
"""
import os, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..', 'tools'))
import emu_load as L
from unicorn.x86_const import *

orig, dll = sys.argv[1:3]
sw = sys.argv[3] if len(sys.argv) > 3 else None

KEY_N, P_COL, P_TAB, P_MODE, P_GEN = 0x4d9141, 0x50870c, 0x508714, 0x508718, 0x508710
HRZ_DISPLAY, HRZ_BLACK, HRZ_BACK, VIEW = 0x4ec9b8, 0x4ec910, 0x4ed1bc, 0x50f570
CUR_TAB, CUR_COL, TABLES, TRACK, SEGMENT, SPLIT = 0x4d3074, 0x4d3078, 0x4ea440, 0x50f580, 0x50f594, 0x50ffd8
REPLAY, DASH_STYLE = 0x50ffe4, 0x50fe2c

def cstr_len(p):
    n = 0
    while e.uc.mem_read(p + n, 1)[0]: n += 1
    return n
api = {'GetFileAttributesA': (4, lambda p: 0xffffffff), 'FindFirstFileA': (8, lambda *a: 0xffffffff),
       'SetErrorMode': (4, lambda m: 0), 'CreateFileA': (28, lambda *a: 0x77),     # debug build: dashlog.txt
       'WriteFile': (20, lambda *a: 1), 'CloseHandle': (4, lambda h: 1), 'SetFilePointer': (16, lambda *a: 0),
       'lstrlenA': (4, cstr_len)}
e = L.dll_build(orig, dll, api)
assert L.dll_apply(e) == 1, 'patcher failed'
night_entry = e.hook_target(0x461bdd)
assert night_entry != 0x42ce30, 'night check not patched'
setup_entry = e.hook_target(0x475c20)
unload_entry = e.hook_target(0x475bf0)
teardown_entry = e.hook_target(0x46db9b)
assert teardown_entry != 0x4579e0, 'night race end not patched'
e.uc.mem_write(0x42ce30, b'\xc3')              # horizon file loader: not run here
e.uc.mem_write(0x484971, b'\xc3')              # the game's sprintf (debug build's dash log lines): not run here

calls = []
def rec(name):
    def f(a):
        if name == 'table': calls.append((name, a, bytes(e.uc.mem_read(a, 64))))
        else: calls.append((name, a))
    return f
stub = {P_COL: e.add_stub('grFogColorValue', 4, rec('colour')),
        P_TAB: e.add_stub('grFogTable', 4, rec('table')),
        P_MODE: e.add_stub('grFogMode', 4, rec('mode')),
        P_GEN: e.add_stub('guFogGenerateExp', 8, lambda t, d: None)}
others = {a: e.add_stub('other%x' % a, 4, lambda *x: None) for a in (0x508700, 0x508704, 0x508708, 0x50871c)}
for a, s in list(stub.items()) + list(others.items()): e.w32(a, s)

fails = 0
def check(name, ok):
    global fails
    print('%-66s %s' % (name, 'ok' if ok else 'FAIL'))
    fails += not ok

def pointers(): return {a: e.r32(a) for a in list(stub) + list(others)}
WATCH = [(0x4ec900, 0x100), (0x4ed1b0, 0x20), (0x50f560, 0x20), (0x508700, 0x20), (0x50be10, 0x20), (0x50bed0, 0x20)]
def snap(): return [bytes(e.uc.mem_read(a, n)) for a, n in WATCH]

def race(n_held, view, hrz, track=3, replay=0):
    """Night check, the game's own fog set-up, race set-up hook. Returns nothing; state stays in memory."""
    e.uc.mem_write(KEY_N, bytes([n_held])); e.w32(REPLAY, replay)
    e.w32(VIEW, view); e.w32(HRZ_DISPLAY, hrz); e.w32(HRZ_BLACK, 0); e.w32(HRZ_BACK, 0x00405060); e.w32(TRACK, track)
    e.w32(SPLIT, 1)                            # one-screen dash loading is not part of this test
    e.call(night_entry)

# ---- night table against the software version ----
tab = bytes(e.uc.mem_read(e.call(e.syms['ult_test_night_table']) and e.uc.reg_read(UC_X86_REG_EAX), 64))
try:
    import pefile, fog_tables
except ImportError:
    fog_tables = None
if sw and fog_tables:
    r, want = fog_tables.night_table(pefile.PE(sw))
    check('night table = software version night curve (fog_tables.py)', list(tab) == want)
    check('night colour in the software version = 10, 10, 10', tuple(r['target']) == (10, 10, 10))
else:
    print('(no software exe given, or tools/fog_tables.py not present: night table not compared)')

# ---- day race ----
p0 = pointers(); s0 = snap()
race(0, view=0, hrz=1)
s_day = snap()
e.call(0x42b284, regs={UC_X86_REG_EAX: 3})
check('day: game fog pointers unchanged after the night check', pointers() == p0)
check('day: game fog reaches the driver unchanged (Pacific Spirit colour)', ('colour', 0xff848284) in calls)
e.call(setup_entry); e.call(unload_entry)
check('day: view distance, horizon display, sky untouched by us', e.r32(VIEW) == 0 and e.r32(HRZ_DISPLAY) == 1
      and e.r32(HRZ_BLACK) == 0 and e.r32(HRZ_BACK) == 0x00405060)
check('day: game fog pointers unchanged after race end', pointers() == p0)

# ---- night race ----
calls.clear()
race(1, view=0, hrz=1, track=0)
p_n = pointers()
check('night: three fog pointers replaced, the other five untouched',
      all(p_n[a] != p0[a] for a in (P_COL, P_TAB, P_MODE)) and all(p_n[a] == p0[a] for a in others) and p_n[P_GEN] == p0[P_GEN])
check('night: black horizon set and background colour black', e.r32(HRZ_BLACK) == 1 and e.r32(HRZ_BACK) == 0)
e.call(0x42b284, regs={UC_X86_REG_EAX: 0})     # the game's race fog set-up, Proving Grounds
modes = [c[1] for c in calls if c[0] == 'mode']
cols = [c[1] for c in calls if c[0] == 'colour']
tabs = [c[2] for c in calls if c[0] == 'table']
check('night: race fog set-up reaches the driver as table fog (mode 2)', modes == [2])
check('night: ... with colour 10, 10, 10 only', cols and set(cols) == {0xff0a0a0a})
check('night: ... with the night table only', tabs and set(tabs) == {tab})
check("night: the game's own record of its fog unchanged (its colour and table 0)",
      e.r32(CUR_COL) == 0xff000204 and e.r32(CUR_TAB) == 0)
calls.clear()
e.w32(TRACK, 0); e.w32(SEGMENT, 0x230)          # Proving Grounds dark band
e.call(0x427690, regs={UC_X86_REG_EAX: 1})     # the game's per-frame fog choice
cols = [c[1] for c in calls if c[0] == 'colour']
tabs = [c[2] for c in calls if c[0] == 'table']
check("night: per-frame band (game asks for 3e3e3e, table 19) -> night colour and table",
      cols == [0xff0a0a0a] and tabs == [tab] and e.r32(CUR_COL) == 0xff3e3e3e and e.r32(CUR_TAB) == 19)

# race set-up hook: shortest view distance applied by the game's own routine, horizon display off
e.call(setup_entry)
view_after, block = e.r32(VIEW), bytes(e.uc.mem_read(0x50be10, 0x20)) + bytes(e.uc.mem_read(0x50bed0, 0x20))
e.w32(VIEW, 2); e.call(0x444ad0)
block2 = bytes(e.uc.mem_read(0x50be10, 0x20)) + bytes(e.uc.mem_read(0x50bed0, 0x20))
check('night: view distance step 2 (shortest), applied as the game applies it', view_after == 2 and block == block2)
check('night: horizon display off for the race', e.r32(HRZ_DISPLAY) == 0)

# race end
calls.clear()
e.call(unload_entry)
check('race end: game fog pointers back', pointers() == p0)
check("race end: the game's own table 19 and colour 3e3e3e sent again",
      ('table', TABLES + 64 * 19, bytes(e.uc.mem_read(TABLES + 64 * 19, 64))) in calls and ('colour', 0xff3e3e3e) in calls)
check("race end: player's view distance (far) and horizon display (on) restored", e.r32(VIEW) == 0 and e.r32(HRZ_DISPLAY) == 1)

# ---- day race after a night race ----
calls.clear()
race(0, view=1, hrz=0)
e.call(0x42b284, regs={UC_X86_REG_EAX: 2})
e.call(setup_entry)
check('day after night: nothing installed, Outback fog unchanged', pointers() == p0 and ('colour', 0xffcc6134) in calls
      and not any(c[0] == 'table' and c[2] == tab for c in calls))
check('day after night: view distance and horizon display untouched', e.r32(VIEW) == 1 and e.r32(HRZ_DISPLAY) == 0)
e.call(unload_entry)

# ---- replay of a night race: night without N; replay of a day race: day ----
race(1, view=0, hrz=1, track=0); e.call(setup_entry); e.call(unload_entry)
race(0, view=0, hrz=1, track=0, replay=2)
check('replay of a night race, N not held: night', pointers() != p0 and e.r32(HRZ_BLACK) == 1)
e.call(setup_entry); e.call(unload_entry)
check('... race end after the replay: pointers and settings back', pointers() == p0 and e.r32(VIEW) == 0 and e.r32(HRZ_DISPLAY) == 1)
race(0, view=0, hrz=1, track=0)                 # a day race
e.call(setup_entry); e.call(unload_entry)
race(0, view=0, hrz=1, track=0, replay=2)
check('replay of a day race, N not held: day', pointers() == p0 and e.r32(HRZ_BLACK) == 0)
e.call(setup_entry); e.call(unload_entry)
race(1, view=0, hrz=1, track=0, replay=2)
check('replay of a day race, N held: night', pointers() != p0)
e.call(setup_entry); e.call(unload_entry)

# ---- split screen night race: the game skips the cockpit unload; the teardown hook ends the race ----
race(1, view=0, hrz=1, track=2)
e.call(setup_entry)
check('split screen night: view distance 2, horizon off', e.r32(VIEW) == 2 and e.r32(HRZ_DISPLAY) == 0)
e.w32(DASH_STYLE, 0xffffffff)                  # no cockpit: the game's 0x4579e0 does not reach the unload
e.call(teardown_entry)
check('split screen night: teardown puts pointers, view distance, horizon display back',
      pointers() == p0 and e.r32(VIEW) == 0 and e.r32(HRZ_DISPLAY) == 1)
e.w32(DASH_STYLE, 0)

# ---- one-player night race: teardown first, then the cockpit unload inside it; restored once ----
race(1, view=1, hrz=1, track=0)
e.call(setup_entry)
e.call(teardown_entry)                          # night race end, then 0x4579e0 -> cockpit unload -> race end again
check('one-player night through the teardown: pointers, view distance (1), horizon display back',
      pointers() == p0 and e.r32(VIEW) == 1 and e.r32(HRZ_DISPLAY) == 1)
e.w32(VIEW, 0)                                  # the player changes it in the menus
e.call(unload_entry); e.call(teardown_entry)    # any later race end call changes nothing
check('... a later race end call changes nothing', pointers() == p0 and e.r32(VIEW) == 0 and e.r32(HRZ_DISPLAY) == 1)

# ---- a night race that never reached race end: the next night check tidies up and restores ----
race(1, view=0, hrz=1, track=0); e.call(setup_entry)
e.uc.mem_write(KEY_N, bytes([0])); e.w32(REPLAY, 0)
e.call(night_entry)
check('night race without race end, next check: pointers and settings back',
      pointers() == p0 and e.r32(VIEW) == 0 and e.r32(HRZ_DISPLAY) == 1)
e.call(setup_entry); e.call(unload_entry)

race(0, view=0, hrz=1)
e.call(setup_entry); e.call(teardown_entry)
check('day race through the teardown hook: untouched', pointers() == p0 and e.r32(VIEW) == 0 and e.r32(HRZ_DISPLAY) == 1)

print('PASS' if not fails else 'FAIL')
sys.exit(1 if fails else 0)
