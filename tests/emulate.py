"""Execute le vrai code de Discord.exe et le vrai code des boutons ensemble, dans un emulateur.
Usage : python tests/emulate.py Discord.exe offsets.txt ui_shim.dll      (pip install unicorn pefile)"""
import struct, sys
import pefile
from unicorn import *
from unicorn.x86_const import *
exe, offs, shim = sys.argv[1:4]
O = {}; icons = []
for l in open(offs):
    a = l.split()
    if a[0] == "icon": icons.append(a[1])
    elif len(a) == 2 and a[0] != "betterphoenix": O[a[0]] = int(a[1], 16)
def image(path):
    p = pefile.PE(path, fast_load=True); d = open(path, "rb").read(); return p, d
pe, d = image(exe); B = pe.OPTIONAL_HEADER.ImageBase
mu = Uc(UC_ARCH_X86, UC_MODE_64)
def load(p, d):
    b = p.OPTIONAL_HEADER.ImageBase; mu.mem_map(b, (p.OPTIONAL_HEADER.SizeOfImage + 0xfff) & ~0xfff)
    for s in p.sections:
        n = min(s.SizeOfRawData, s.Misc_VirtualSize)
        if n: mu.mem_write(b + s.VirtualAddress, d[s.PointerToRawData:s.PointerToRawData + n])
load(pe, d)
ps, ds = image(shim); S = ps.OPTIONAL_HEADER.ImageBase
assert S + ps.OPTIONAL_HEADER.SizeOfImage < B or S > B + pe.OPTIONAL_HEADER.SizeOfImage
load(ps, ds); ps.parse_data_directories([0, 1])
E = {s.name.decode(): S + s.address for s in ps.DIRECTORY_ENTRY_EXPORT.symbols if s.name}
STACK, HEAP, TRAP, CAVE, W = 0x10000000, 0x20000000, 0x30000000, B - 0x100000, 0x40000000
for a, n in ((STACK, 0x200000), (HEAP, 0x400000), (TRAP, 0x10000), (CAVE, 0x2000), (W, 0x200000)): mu.mem_map(a, n)
q = lambda a: struct.unpack("<Q", mu.mem_read(a, 8))[0]
w = lambda a, v: mu.mem_write(a, struct.pack("<Q", v & (2**64 - 1)))
imports = {}
for e in ps.DIRECTORY_ENTRY_IMPORT:
    for i in e.imports:
        t = TRAP + 0x100 + 16 * len(imports); imports[t] = (i.name or b"?").decode(); w(i.address, t)
heap = [HEAP]; R = lambda r: mu.reg_read(r)
def alloc(n): p = heap[0]; heap[0] = (p + n + 31) & ~15; assert heap[0] < HEAP + 0x400000; return p
def crt(name):
    a, b, c = R(UC_X86_REG_RCX), R(UC_X86_REG_RDX), R(UC_X86_REG_R8)
    if name == "malloc": return alloc(a)
    if name == "calloc": return alloc(a * b)
    if name == "free": return 0
    if name in ("memcpy", "memmove"): mu.mem_write(a, bytes(mu.mem_read(b, c))); return a
    if name == "memset": mu.mem_write(a, bytes([b & 255]) * c); return a
    raise Exception("import non prevu : " + name)
handlers = {}
def ret(v):
    sp = R(UC_X86_REG_RSP); mu.reg_write(UC_X86_REG_RAX, v); mu.reg_write(UC_X86_REG_RIP, q(sp)); mu.reg_write(UC_X86_REG_RSP, sp + 8)
def code(u, a, n, _):
    if a in imports: ret(crt(imports[a]))
    elif a in handlers:
        r = handlers[a]()
        if r is not None: ret(r)
mu.hook_add(UC_HOOK_CODE, code)
def bad(u, t, a, n, v, _): print("acces memoire invalide", hex(a), "depuis", hex(R(UC_X86_REG_RIP))); return False
mu.hook_add(UC_HOOK_MEM_INVALID, bad)
ARG = (UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9)
def call(f, *a):
    sp = STACK + 0x180000 - 8; w(sp, TRAP); mu.reg_write(UC_X86_REG_RSP, sp)
    for r, v in zip(ARG, a): mu.reg_write(r, v)
    for i, v in enumerate(a[4:]): w(sp + 0x28 + 8 * i, v)
    mu.emu_start(f, TRAP, count=2000000); assert R(UC_X86_REG_RIP) == TRAP; return R(UC_X86_REG_RAX)
def text(s): b = s.encode(); p = alloc(len(b) + 1); mu.mem_write(p, b + b"\0"); return p, len(b)
def string(p, n): return bytes(mu.mem_read(p, n)).decode()

SP = STACK + 0x80000; BP = SP + 0x80
def run_list():
    keys = []; w(BP+0x510, 64); w(BP+0x518, W); w(BP+0x520, 5); w(BP+0x3e8, 64); w(BP+0x3f0, W+0x8000); w(BP+0x3f8, 5)
    # les deux seuls appels de la boucle : index par cle, hash de cle (adresses lues dans le code)
    def rel(a): return a + 5 + struct.unpack("<i", mu.mem_read(a + 1, 4))[0]
    calls = [a for a in range(B+O["loop_cmp"]+10, B+O["loop_end"]) if a in CALLS]
    def key(): keys.append(string(R(ARG[0]), R(ARG[1]))); return 0x1000 + len(keys)
    handlers.update({rel(calls[0]): lambda: 0, rel(calls[-2]): key})
    mu.reg_write(UC_X86_REG_RSP, SP); mu.reg_write(UC_X86_REG_RBP, BP)
    mu.emu_start(B + O["loop_lea"] - 3, B + O["loop_end"], count=200000); assert R(UC_X86_REG_RIP) == B + O["loop_end"]
    n = q(BP+0x520); assert n == q(BP+0x3f8); handlers.clear()
    return keys, [struct.unpack("<4I", mu.mem_read(W+16*i, 16)) for i in range(5, n)]
import capstone
CALLS = {i.address for i in capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64).disasm(bytes(mu.mem_read(B+O["loop_cmp"]+10, O["loop_end"]-O["loop_cmp"]-10)), B+O["loop_cmp"]+10) if i.mnemonic == "call"}

def run_row(slot):
    """de l'appel dans la ligne jusqu'a la pose du clic : ce que Discord dessine vraiment"""
    got = {}; self_ = W + 0x20000; items = W + 0x40000; tag = W + 0x41000; mu.mem_write(self_, b"\0" * 0x1000)
    w(self_ + O["items_off"], items); mu.mem_write(items, struct.pack("<4I", 0, 0, 0, 0) * 3 + struct.pack("<4I", O["tile_tag"], slot, 0, 0)); mu.mem_write(tag, struct.pack("<I", O["tile_tag"]))
    def t():
        m = q(R(UC_X86_REG_RSP) + 0x28); got["label"] = string(q(m), q(m + 8)); got["key"] = string(R(ARG[1]), R(ARG[2])); got["hash"] = R(ARG[3])
        out = R(ARG[0]); mu.mem_write(out, b"\x18" + b"\0" * 7); w(out + 8, q(m)); w(out + 16, q(m + 8)); return out
    def dr():
        sp = R(UC_X86_REG_RSP); p = q(sp + 0x30); got["icon"] = icons[struct.unpack("<H", mu.mem_read(sp + 0x28, 2))[0]]
        ids = {string(R(ARG[2]), 13), string(R(ARG[3]), 13), string(q(p + 0x18), 13), string(q(p + 0x28), 13)}; assert len(ids) == 1; got["id"] = ids.pop()
        assert struct.unpack("<H", mu.mem_read(p + 0x38, 2))[0] == icons.index(got["icon"]) and q(p + 0x20) == q(p + 0x30) == 13; return R(ARG[0])
    handlers[B + O["text_fn"]] = t; handlers[B + O["draw_fn"]] = dr
    # on saute la suite de la fonction, sauf l'instruction qui choisit la vtable
    def after():
        for r in (UC_X86_REG_RDI,): mu.reg_write(r, 0)
        mu.reg_write(UC_X86_REG_RIP, B + O["vt_lea"])
    handlers[B + O["draw_call"] + 5] = after
    def vt(): got["vt"] = R(UC_X86_REG_RDI); mu.emu_stop()
    handlers[B + O["vt_lea"] + 7] = vt
    sp = STACK + 0x180000 - 0x100; mu.reg_write(UC_X86_REG_RSP, sp); w(sp + 0x20, W + 0x50000); w(sp + 0x28, W + 0x51000)
    for r, v in zip(ARG, (W + 0x60000, self_, 3, tag)): mu.reg_write(r, v)
    mu.emu_start(B + O["row_call"], 0, count=200000); handlers.clear(); return got

orig = run_list(); native = run_row(0); vt0 = B + O["vtable"]
print("sans mod :", orig[0], "|", native["label"], native["icon"])
assert orig == (["rail-add", "rail-discover"], [(13, 0, 0, 0), (14, 0, 0, 0)]) and native["vt"] == vt0
names = [n for n in "timestamp image_size loop_lea loop_cmp loop_end table table_count row_call tile_fn text_call text_fn draw_call draw_fn vt_lea vtable items_off tile_tag default_icon".split()]
v = alloc(4 * len(names)); mu.mem_write(v, struct.pack("<%dI" % len(names), *[O[n] for n in names])); P = alloc(1024)
size = call(E["t_patch_size"]); stubs, cave = CAVE, CAVE + 0x1000
call(E["t_setup"], v, B, cave, stubs, P)
for i in range(6):
    b = bytes(mu.mem_read(P + i * size, size)); rva, n, mask = struct.unpack_from("<IBB", b); exp, new = b[6:16], b[16:26]
    cur = bytes(mu.mem_read(B + rva, n)); assert cur[:mask] == exp[:mask]; mu.mem_write(B + rva, new[:n]); print("  patch %x : %s -> %s" % (rva, cur.hex(), new[:n].hex()))
mu.ctl_flush_tb()
assert run_list() == orig; n2 = run_row(0); assert n2 == native, (n2, native); print("mod sans bouton : rien ne change")
def add(l, icon): p, n = text(l); return call(E["t_add"], p, n, icons.index(icon))
a = add("Été 🐟 un libellé bien plus long que treize", "Star"); b = add("B", "Heart")
k, it = run_list(); print("2 boutons :", k, it); assert k[:2] == orig[0] and len(set(k)) == 4 and [x[0] for x in it] == [13, 14, 15, 15]
r1, r2 = run_row(it[2][1]), run_row(it[3][1]); print("  ", r1, "\n  ", r2)
assert r1["label"].startswith("Été 🐟") and r1["icon"] == "Star" and r1["id"] == k[2] and r2["label"] == "B" and r2["icon"] == "Heart" and r2["id"] == k[3] and r1["hash"] != r2["hash"]
def click(r): call(q(r["vt"] + 0x28), 1, 2, 3, 4); return call(E["t_clicked"]) & 0xffffffff
assert click(r1) == a & 0xffffffff and click(r2) == b & 0xffffffff and [q(r1["vt"] + 8 * i) for i in range(4)] == [q(vt0 + 8 * i) for i in range(4)]
p, n = text("Nouveau"); assert call(E["t_update"], a, p, n, icons.index("Bell")) & 255 == 1
k2, it2 = run_list(); r = run_row(it2[2][1]); assert r["label"] == "Nouveau" and r["icon"] == "Bell" and k2[2] != k[2] and k2[3] == k[3] and click(r) == a & 0xffffffff
call(E["t_remove"], a); k3, it3 = run_list(); assert k3 == [*orig[0], k[3]] and it3[2] == it2[3]
gone = run_row(it2[2][1]); assert gone["label"] == "Nouveau"; click(r2); assert click(gone) == b & 0xffffffff  # clic sur un bouton retire : sans effet
assert run_row(0) == native
ids = [add("n%d" % i, "Star") for i in range(40)]; assert sum(1 for i in ids if i & 0xffffffff) == 31; k4, it4 = run_list(); assert len(k4) == len(set(k4)) == 34
assert all(run_row(x[1])["id"] == key for x, key in zip(it4[2:], k4[2:]))
print("mise a jour, retrait, 32 boutons au maximum : OK")
