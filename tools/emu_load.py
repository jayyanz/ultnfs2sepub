"""Emulator set-ups for the tests (Unicorn).

  dll_build(original_exe, dll) : the original NFS2SEA.EXE plus a test build of our glide2x.dll
                                 (ULT_TEST=1 build/build_mingw.sh); the DLL's own patcher applies the
                                 cockpit in emulated memory, exactly as in the game.
  asm_build(patched_exe, map)  : an exe-patch build of the assembly cockpit, with routine addresses
                                 from its NASM map file (used by the development repository's
                                 assembly comparison tests).

Both return an Emu with the same memory layout for the game, so a test can run the same inputs
through either and compare what comes out. Hook targets are read from the exe's patched call
sites, so a test does not need to know where the code lives.
"""
import struct, pefile
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE
from unicorn.x86_const import *

EXE_BASE, EXE_SIZE = 0x400000, 0x300000      # exe image (+ room for an exe-patch build's extra section)
STK, STK_SIZE = 0x30000000, 0x100000
STOP = 0x3ff00000                             # return address that ends a call
STUBS = 0x3fe00000                            # Windows API stand-ins for the DLL
HEAP = 0x70000000                             # VirtualAlloc pool for the DLL
DLL_BASE = 0x60000000                         # where the DLL is placed (relocated)


def map_image(uc, path, base, size=None):
    """Lay out a PE file as the loader does: each section's raw data at its RVA, .bss zero."""
    pe = pefile.PE(path)
    data = open(path, 'rb').read()
    size = size or ((pe.OPTIONAL_HEADER.SizeOfImage + 0xfff) & ~0xfff)
    uc.mem_map(base, size)
    uc.mem_write(base, data[:pe.OPTIONAL_HEADER.SizeOfHeaders])
    for s in pe.sections:
        if s.PointerToRawData and s.SizeOfRawData:
            uc.mem_write(base + s.VirtualAddress, data[s.PointerToRawData:s.PointerToRawData + s.SizeOfRawData])
    return pe


class Emu:
    def __init__(self):
        self.uc = Uc(UC_ARCH_X86, UC_MODE_32)
        self.uc.mem_map(STK, STK_SIZE)
        self.uc.mem_map(STOP, 0x1000)
        self.uc.mem_map(STUBS, 0x10000)
        self.stubs = {}                       # address -> (name, argbytes, python fn)
        self.uc.hook_add(UC_HOOK_CODE, self._hook, begin=STUBS, end=STUBS + 0x10000)
        self.syms = {}

    # -- memory helpers --
    def r32(self, a): return struct.unpack('<I', self.uc.mem_read(a, 4))[0]
    def w32(self, a, v): self.uc.mem_write(a, struct.pack('<I', v & 0xffffffff))

    def add_stub(self, name, argbytes, fn):
        a = STUBS + 0x10 * (len(self.stubs) + 1)
        self.stubs[a] = (name, argbytes, fn)
        return a

    def _hook(self, uc, addr, size, _):
        if addr not in self.stubs: return
        name, nb, fn = self.stubs[addr]
        esp = uc.reg_read(UC_X86_REG_ESP)
        args = [self.r32(esp + 4 + 4 * k) for k in range(nb // 4)]
        v = fn(*args)
        ra = self.r32(esp)
        uc.reg_write(UC_X86_REG_ESP, esp + 4 + nb)
        if v is not None: uc.reg_write(UC_X86_REG_EAX, v & 0xffffffff)
        uc.reg_write(UC_X86_REG_EIP, ra)

    def call(self, fn, stack_args=b'', regs=None, count=50_000_000):
        """Calls fn with the given bytes on the stack above the return address; returns esp at entry."""
        sp = STK + 0x80000
        self.uc.mem_write(sp, struct.pack('<I', STOP) + stack_args)
        self.uc.reg_write(UC_X86_REG_ESP, sp)
        for r, v in (regs or {}).items(): self.uc.reg_write(r, v)
        self.uc.emu_start(fn, STOP, count=count)
        return sp

    def hook_target(self, site):
        """Target of the call or jmp rel32 written at a hook site."""
        return (site + 5 + struct.unpack('<i', self.uc.mem_read(site + 1, 4))[0]) & 0xffffffff


def asm_build(patched_exe, map_path):
    import re
    e = Emu()
    map_image(e.uc, patched_exe, EXE_BASE, EXE_SIZE)
    for m in re.finditer(r'\s+[0-9A-F]+\s+([0-9A-F]+)\s+(\S+)', open(map_path).read()):
        e.syms[m.group(2)] = int(m.group(1), 16)
    e.kind = 'asm'
    return e


def dll_build(original_exe, dll_path, api_extra=None):
    e = Emu()
    map_image(e.uc, original_exe, EXE_BASE, EXE_SIZE)
    pe = pefile.PE(dll_path)
    orig_base = pe.OPTIONAL_HEADER.ImageBase
    pe.relocate_image(DLL_BASE)
    img = pe.get_memory_mapped_image()
    size = (pe.OPTIONAL_HEADER.SizeOfImage + 0xfff) & ~0xfff
    e.uc.mem_map(DLL_BASE, size)
    e.uc.mem_write(DLL_BASE, img[:size])
    # Windows API stand-ins: enough for the DLL's patcher and its helpers
    heap = [HEAP]
    def valloc(addr, size, typ, prot):
        if addr: return 0                     # a fixed address is never free here: exercise the relocation path
        a = heap[0]; n = (size + 0xffff) & ~0xffff
        e.uc.mem_map(a, n); heap[0] += n + 0x10000
        return a
    api = {
        'VirtualAlloc': (16, valloc), 'VirtualProtect': (16, lambda a, n, p, old: (e.w32(old, 0x40), 1)[1]),
        'FlushInstructionCache': (12, lambda *a: 1), 'GetCurrentProcess': (0, lambda: 0xffffffff),
        'GetModuleFileNameA': (12, lambda h, buf, n: (e.uc.mem_write(buf, b'C:\\GAME\\X\0'), 9)[1]),
        'GetEnvironmentVariableA': (12, lambda *a: 0), 'SetEnvironmentVariableA': (8, lambda *a: 1),
        'GetTickCount': (0, lambda: 0), 'GetVersion': (0, lambda: 0x80000a04),
        'GetModuleHandleA': (4, lambda name: 0),   # no nfs2glide.dll here: the 3dfx paths, as on Windows 98
    }
    api.update(api_extra or {})
    for imp in pe.DIRECTORY_ENTRY_IMPORT:
        for i in imp.imports:
            name = i.name.decode()
            nb, fn = api.get(name, (0, None))
            if fn is None:
                def fn(*a, _n=name): raise RuntimeError(f'DLL called {_n}, not stubbed')
            e.w32(i.address,                         e.add_stub(name, nb, fn))
    for s in pe.DIRECTORY_ENTRY_EXPORT.symbols:
        if s.name: e.syms[s.name.decode()] = DLL_BASE + s.address
    e.kind = 'dll'
    return e


def dll_apply(e, force_relocate=0):
    """Runs the DLL's own patcher (test export ult_test_apply) on the emulated exe."""
    e.call(e.syms['ult_test_apply'], struct.pack('<II', 0, force_relocate))
    return e.uc.reg_read(UC_X86_REG_EAX)
