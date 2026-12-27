"""Execute le vrai code de Discord.exe et le vrai code des boutons ensemble, dans un emulateur.
Usage : python tests/emulate.py Discord.exe offsets.txt ui_shim.dll      (pip install unicorn pefile)"""
import json, struct, sys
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
    if name == "memcmp": x, y = bytes(mu.mem_read(a, c)), bytes(mu.mem_read(b, c)); return ((x > y) - (x < y)) & 0xffffffff
    if name == "strtoul": return int(bytes(mu.mem_read(a, 8)), 16)
    if name == "memchr": i = bytes(mu.mem_read(a, c)).find(bytes([b & 255])); return a + i if i >= 0 else 0
    if name == "strlen":
        n = 0
        while mu.mem_read(a + n, 1) != b"\0": n += 1
        return n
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
def call(f, *a, count=2000000):
    sp = STACK + 0x180000 - 8; w(sp, TRAP); mu.reg_write(UC_X86_REG_RSP, sp)
    for r, v in zip(ARG, a): mu.reg_write(r, v)
    for i, v in enumerate(a[4:]): w(sp + 0x28 + 8 * i, v)
    mu.emu_start(f, TRAP, count=count); assert R(UC_X86_REG_RIP) == TRAP; return R(UC_X86_REG_RAX)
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
old = {n: bytes(mu.mem_read(B + O[n], 18)) for n in O if n.startswith("page_")}
names = [n for n in "timestamp image_size loop_lea loop_cmp loop_end table table_count row_call tile_fn text_call text_fn draw_call draw_fn vt_lea vtable items_off tile_tag default_icon page_sec_lea1 page_sec_lea2 page_sec_lea3 page_sections page_section_count page_icon_lea "
         "page_icons page_count page_label page_label_tail page_filter page_call page_loc page_any page_text page_child page_flex page_col page_gap "
         "page_alt page_alt_label page_alt_case page_case page_visible "
         "theme_lea1 theme_lea2 theme_lea3 theme_table theme_size theme_once theme_names theme_colors theme_json theme_json_size theme_skip theme_current "
         "theme_set theme_refresh theme_id_off theme_mix_off theme_call theme_rail glass_set glass_kind glass_hwnd btn_new btn_any div_new div_push".split()]
v = alloc(4 * len(names)); mu.mem_write(v, struct.pack("<%dI" % len(names), *[O[n] for n in names])); P = alloc(1024)
# Discord fills its theme table at startup from the embedded JSON; done here in Python
if O["theme_table"]:
    themes = json.loads(mu.mem_read(B + O["theme_json"], O["theme_json_size"]))["themes"]
    mu.mem_write(B + O["theme_once"], b"\0" * 4)
    for t, x in enumerate(themes):
        a = B + O["theme_table"] + t * O["theme_size"]; mu.mem_write(a, bytes([0xa0 + t]) * 0x60)
        mu.mem_write(a + 0x60, struct.pack("<%dI" % O["theme_colors"], *[int(c[1:], 16) for c in x["colors"].values()])); mu.mem_write(a + O["theme_size"] - 4, bytes([t]))
size = call(E["t_patch_size"]); stubs, cave = CAVE, CAVE + 0x1000
puzzle = alloc(8); mu.mem_write(puzzle, struct.pack("<II", icons.index("PuzzlePiece"), icons.index("PaintPalette")))
count = call(E["t_setup"], v, B, cave, stubs, P, puzzle, len(icons), count=50000000) & 0xffffffff; assert count == 6 + 7 * bool(O["page_call"]) + 3 * bool(O["page_alt"]) + 5 * bool(O["theme_table"]), string(call(E["t_why"]), 80)
for i in range(count):
    b = bytes(mu.mem_read(P + i * size, size)); rva, n, mask = struct.unpack_from("<IBB", b); exp, new = b[6:24], b[24:42]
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

# ---- themes
def themes_test():
    size, table = O["theme_size"], B + O["theme_table"]; app = W + 0x100000; ctx = W + 0x101000
    copy = alloc(4 * size); mu.mem_write(copy, bytes(mu.mem_read(table, 4 * size)))
    def start(lea): return max(a for a in range(B + lea - 0x50, B + lea) if mu.mem_read(a, 5) == b"\x53\x48\x83\xec\x20")
    colors, theme = start(O["theme_lea1"]), start(O["theme_lea2"])
    for t in (table, copy):  # before, then after the change
        for i in range(4): assert call(colors, i) == t + i * size + 0x60 and call(theme, i) == t + i * size
        mu.reg_write(UC_X86_REG_RAX, size); mu.emu_start(B + O["theme_lea3"], 0, count=2); assert R(UC_X86_REG_RDX) == t + size
        w(call(E["t_themes"]), copy)
    # drawing of the server list: app is saved, every argument reaches Discord's function
    gradient = lambda: call(E["t_gradient"]) & 0xffffffff
    got = []; assert call(E["t_refresh"]) & 255 == 0 and gradient() == 0xffffffff  # not drawn yet
    w(ctx, app); w(app - 8, 2**64 - 1)
    handlers[B + O["theme_rail"]] = lambda: got.append([R(r) for r in ARG]) or 7
    sp = STACK + 0x180000; mu.reg_write(UC_X86_REG_RSP, sp)
    for r, v in zip(ARG, (11, 12, ctx, 14)): mu.reg_write(r, v)
    mu.emu_start(B + O["theme_call"], B + O["theme_call"] + 5, count=100); assert got == [[11, 12, ctx, 14]] and R(UC_X86_REG_RAX) == 7 and R(UC_X86_REG_RSP) == sp
    assert q(call(E["t_app"])) == app
    # refresh: refused while Discord uses app, then the shared theme and every window
    calls, now = [], alloc(0x100); mu.mem_write(now + O["theme_id_off"], b"\3"); mu.mem_write(now + O["theme_mix_off"], b"\2")
    handlers[B + O["theme_current"]] = lambda: now if R(ARG[0]) == app else 0
    handlers[B + O["theme_set"]] = lambda: calls.append(("set", R(ARG[0]), R(ARG[1]))) or 0
    handlers[B + O["theme_refresh"]] = lambda: calls.append(("all", R(ARG[0]))) or 0
    assert call(E["t_refresh"]) & 255 == 0 and gradient() == 0xffffffff and not calls
    w(app - 8, 0); assert call(E["t_refresh"]) & 255 == 1 and calls == [("set", 3, app), ("all", app)] and gradient() == 0
    calls.clear(); mu.mem_write(now + O["theme_mix_off"], b"\0"); assert call(E["t_refresh"]) & 255 == 1 and calls == [("all", app)] and gradient() == 1 and calls == [("all", app)]  # gradient theme: kept, and only read
    handlers.clear()
    # a window that already has theme 3 gets it again
    mu.emu_start(B + O["theme_skip"], 0, count=1); assert R(UC_X86_REG_RIP) == B + O["theme_skip"] + 2 + mu.mem_read(B + O["theme_skip"] + 1, 1)[0]
    w(call(E["t_themes"]), table); print("themes: table, app, refresh: OK")
if O["theme_table"]: themes_test()
else: print("no themes for this version")

# ---- settings tab
if not O["page_call"]: print("no settings tab for this version"); sys.exit()
def step(rva, n, **regs):
    for r, x in regs.items(): mu.reg_write(globals()["UC_X86_REG_" + r.upper()], x)
    mu.emu_start(B + rva, 0, count=n)
last = (O["page_section_count"] - 1) * 0x40
def pages(table, i): return list(mu.mem_read(q(table + i * 0x40 + 0x30), q(table + i * 0x40 + 0x38)))
native_table = B + O["page_sections"]
alt = O["page_alt"]; tabs = [p for p in pages(native_table, last // 0x40) if not alt or p != alt] + [0] + [alt] * bool(alt)
step(O["page_sec_lea1"], 3, rsi=last); assert R(UC_X86_REG_RAX) != q(native_table + last + 0x30) and list(mu.mem_read(R(UC_X86_REG_RAX), R(UC_X86_REG_RCX))) == tabs
step(O["page_sec_lea2"], 1); t1 = R(UC_X86_REG_RAX); step(O["page_sec_lea3"], 1); assert t1 == R(UC_X86_REG_R12) and t1 != native_table
for i in range(O["page_section_count"]):
    assert mu.mem_read(t1 + i * 0x40, 0x30) == mu.mem_read(native_table + i * 0x40, 0x30)
    assert pages(t1, i) == (tabs if i * 0x40 == last else pages(native_table, i))
def icon(p): step(O["page_icon_lea"], 2, rax=p); return R(UC_X86_REG_RSI) & 0xffff
assert icons[icon(0)] == "PuzzlePiece" and all(icon(p) == struct.unpack("<H", mu.mem_read(B + O["page_icons"] + 2 * p, 2))[0] for p in range(1, O["page_count"]) if p != alt)
assert not alt or icons[icon(alt)] == "PaintPalette"
def shared(p):
    t = mu.mem_read(p, 1)[0]
    return string(q(p + 8), q(p + 16)) if t == 0x18 else string(p + 1, t) if t < 0x18 else string(q(p + 8) + 16, q(p + 16))
label = alloc(64); fl = max(a for a in range(B + O["page_label"] - 0x40, B + O["page_label"]) if mu.mem_read(a, 5) == b"\x56\x48\x83\xec\x50")
call(fl, label, 0); assert shared(label) == "BetterPhoenix", shared(label)
ff = B + O["page_visible"]
assert call(ff, 0, 0) & 255 == 1 and call(ff, 0, 2**64 - 1) & 255 == 1
if alt:
    call(fl, label, alt); assert shared(label) == "Themes", shared(label)
    assert call(ff, alt, 0) & 255 == 1 and call(ff, alt, 2**64 - 1) & 255 == 1
    # every other page: same answer as Discord's own code, whatever the flags
    ask = lambda: [call(ff, p, f) & 255 for p in range(1, O["page_count"]) if p != alt for f in (0, 1, 2**64 - 1, *(1 << b | o for b in range(0, 64, 8) for o in (0, 1)))]
    ours = ask(); new10 = bytes(mu.mem_read(ff, 10)); mu.mem_write(ff, old["page_visible"][:10]); mu.ctl_flush_tb(); theirs = ask(); mu.mem_write(ff, new10); mu.ctl_flush_tb()
    assert ours == theirs and 0 in theirs and 1 in theirs
print("settings tab: section, icon, label, visibility: OK")

# content: Discord's own code draws the page. Only the last step, into_any, and the element arena are replaced.
call(E["t_page"])
seen, sizes = [], []
def element(x): w(R(ARG[0]), len(seen)); seen.append(x); return R(ARG[0])  # an element is its number in `seen`
def any_(): return element(bytes(mu.mem_read(R(ARG[1]), 0x88)))
def button_():
    b = R(ARG[1]); return element(("button", shared(b + 0x1b8 + 8), shared(b + 0x1e0), mu.mem_read(b + 0x357, 1)[0], q(b + 0x2e8), q(b + 0x2f0)))
def texts(): return [x[1] for x in seen if isinstance(x, tuple) and x[0] != "button"]
if O["btn_new"]: handlers[B + O["btn_any"]] = button_
def text_(): seen.append((R(ARG[1]) & 0xffff, shared(R(ARG[2])), R(ARG[3])))
handlers[B + O["page_any"]] = any_; handlers[B + O["page_text"]] = text_
# thread-local storage, as Windows would set it up, and Discord's allocator (read from the code of div())
TEB = 0x50000000; mu.mem_map(TEB, 0x10000); pe.parse_data_directories([pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_TLS"]])
tls = pe.DIRECTORY_ENTRY_TLS.struct; mu.mem_write(TEB + 0x4000, bytes(mu.mem_read(tls.StartAddressOfRawData, tls.EndAddressOfRawData - tls.StartAddressOfRawData)))
mu.mem_write(tls.AddressOfIndex, b"\0" * 4); w(TEB + 0x58, TEB + 0x2000); w(TEB + 0x2000, TEB + 0x4000); mu.reg_write(UC_X86_REG_GS_BASE, TEB)
def target(a): return a + 5 + struct.unpack("<i", mu.mem_read(a + 1, 4))[0]
div = target(B + O["page_call"] - 16)
new = [a for a in range(div, div + 0x140) if mu.mem_read(a, 1) == b"\xb9" and mu.mem_read(a + 5, 6) == b"\xba\x08\0\0\0\xe8"]; assert len(new) == 1
handlers[target(new[0] + 10)] = lambda: alloc(R(ARG[0]))
out, frame = alloc(64), STACK + 0x100000
mu.reg_write(UC_X86_REG_RSP, frame - 0x400); mu.reg_write(UC_X86_REG_RBP, frame); mu.reg_write(UC_X86_REG_RSI, out)
mu.emu_start(B + O["page_call"] - 30, B + O["page_call"] + 5, count=2000000)
assert R(UC_X86_REG_RIP) == B + O["page_call"] + 5 and R(UC_X86_REG_RSI) == out
print("  ", texts()); assert texts() == ["BetterPhoenix 1.0", "Été 🐟!", "a rather long line, longer than an inline string"]
d = seen[-1]; style = q(struct.unpack_from("<Q", d, 8)[0] + 0x448)  # what flex, flex_col and gap wrote
flags = [struct.unpack("<I", mu.mem_read(B + O[n] + k, 4))[0] for n, k in (("page_flex", 0x31), ("page_col", 0x31), ("page_gap", 0x36))]
assert mu.mem_read(style + flags[0], 1) == mu.mem_read(style + flags[1], 1) == b"\1" and struct.unpack("<f", mu.mem_read(style + flags[2] + 4, 4))[0] == (24.0 if O["btn_new"] else 8.0)
def children(d): return struct.unpack_from("<Q", d, 0x48)[0]  # of a list too long to be inline
if not O["btn_new"]: assert children(d) == 3
else: assert len([x for x in seen if isinstance(x, bytes)]) == 2 and children(seen[-2]) == 3  # one block, in the page
print("settings tab: content: OK")
if alt:  # second tab: from its own entry in Discord's jump table, then page 0 again
    call(E["t_page_themes"])
    for start, want in ((O["page_alt_case"], ["Themes (1 active)", "One", "by me"]), (O["page_case"], ["BetterPhoenix 1.0", "Été 🐟!", "a rather long line, longer than an inline string"])):
        seen.clear(); mu.reg_write(UC_X86_REG_RSP, frame - 0x400); mu.reg_write(UC_X86_REG_RBP, frame); mu.reg_write(UC_X86_REG_RSI, out)
        mu.emu_start(B + start, B + O["page_call"] + 5, count=2000000)
        assert R(UC_X86_REG_RIP) == B + O["page_call"] + 5 and texts() == want, seen
        if O["btn_new"] and len(want) == 3 and want[1] == "One":
            got = [x for x in seen if isinstance(x, tuple) and x[0] == "button"]; divs = [x for x in seen if isinstance(x, bytes)]
            assert [x[1:4] for x in got] == [("bp-create-", "Create", 0), ("bp-open-é.css", "Open", 1), ("bp-delete-one.css", "Delete", 2)], got
            assert len(divs) == 5 and len({x[1] for x in got}) == 3  # two rows, two blocks, the page
            # Discord calls the handler as Rc<dyn Fn>: count, count, payload; table: drop, size, align, ..., call
            for x, action in zip(got, ("create|", "open|é.css", "delete|one.css")):
                assert q(x[4]) == q(x[4] + 8) == 1 << 40 and q(x[5] + 16) == 8
                call(q(x[5] + 0x28), x[4] + 16, 0, 0, 0); assert string(call(E["t_action"]), len(action.encode())) == action
            print("buttons: id, label, look, click: OK")
    print("Themes tab: section, icon, label, visibility, content: OK")
else: print("no Themes tab for this version")
