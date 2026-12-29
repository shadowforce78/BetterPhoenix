"""Execute le vrai code de Discord.exe et le vrai code des boutons ensemble, dans un emulateur.
Usage : python tests/emulate.py Discord.exe offsets.txt ui_shim.dll      (pip install unicorn pefile)"""
import colorsys, json, os, re, struct, sys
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
    if name == "_aligned_malloc": assert b <= 16; return alloc(a)
    if name in ("free", "_aligned_free"): return 0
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
old_rail = bytes(mu.mem_read(B + O["rail_call"] + 1, 4))
old = {n: bytes(mu.mem_read(B + O[n], 18)) for n in O if n.startswith("page_")}
names = [n for n in "timestamp image_size loop_lea loop_cmp loop_end table table_count row_call tile_fn text_call text_fn draw_call draw_fn vt_lea vtable items_off tile_tag default_icon page_sec_lea1 page_sec_lea2 page_sec_lea3 page_sections page_section_count page_icon_lea "
         "page_icons page_count page_label page_label_tail page_filter page_call page_loc page_any page_text page_child page_flex page_col page_gap "
         "page_alt page_alt_label page_alt_case page_case page_visible "
         "theme_lea1 theme_lea2 theme_lea3 theme_table theme_size theme_once theme_names theme_colors theme_json theme_json_size theme_skip theme_current "
         "theme_set theme_refresh theme_id_off theme_mix_off theme_call theme_rail glass_set glass_kind glass_hwnd btn_new btn_any div_new div_push "
         "act_session act_client act_id act_second act_lock act_unlock act_state act_read act_key act_set "
         "page_mods page_mods_label page_mods_case page_mods_load page_load page_mods_section page_menu_lea row_append row_child node_new node_component node_push typing_call typing_due read_now read_collect read_notify read_send read_free read_map read_entry rail_call div_full div_min div_fixed div_center div_pad tip_lea tip_table tip_client tip_server srv_owner srv_boosts srv_locale srv_members srv_joined srv_roles srv_channels chan_map chan_get chan_type user_map user_get panel_call text_cut div_style st_size st_least st_grow st_shrink st_basis st_padding st_align st_background st_border st_border_color st_radius "
         "menu_call menu_rows menu_grow menu_item menu_guild menu_user srv_people person_size person_id person_roles role_size role_name role_perms role_pos "
         "room_call room_clean room_id room_app chan_guild chan_parent chan_rules "
         "split_call split_refuse split_submit split_window split_editor split_read split_text split_update split_change split_type split_paste split_long".split()]
v = alloc(4 * len(names)); mu.mem_write(v, struct.pack("<%dI" % len(names), *[O[n] for n in names])); P = alloc(4096)
# Discord fills its theme table at startup from the embedded JSON; done here in Python
if O["theme_table"]:
    themes = json.loads(mu.mem_read(B + O["theme_json"], O["theme_json_size"]))["themes"]
    mu.mem_write(B + O["theme_once"], b"\0" * 4)
    for t, x in enumerate(themes):
        a = B + O["theme_table"] + t * O["theme_size"]; mu.mem_write(a, bytes([0xa0 + t]) * 0x60)
        mu.mem_write(a + 0x60, struct.pack("<%dI" % O["theme_colors"], *[int(c[1:], 16) for c in x["colors"].values()])); mu.mem_write(a + O["theme_size"] - 4, bytes([t]))
size = call(E["t_patch_size"]); stubs, cave = CAVE, CAVE + 0x1000
puzzle = alloc(16); mu.mem_write(puzzle, struct.pack("<III", *map(icons.index, ("PuzzlePiece", "PaintPalette", "Wrench"))))
count = call(E["t_setup"], v, B, cave, stubs, P, puzzle, len(icons), count=50000000) & 0xffffffff; assert count == 6 + 7 * bool(O["page_call"]) + 3 * bool(O["page_alt"]) + 4 * bool(O["page_mods"]) + 5 * bool(O["theme_table"]) + bool(O["row_append"]) + bool(O["rail_call"]) + bool(O["tip_lea"]) + bool(O["panel_call"]) + bool(O["menu_call"]) + bool(O["room_call"]) + 2 * bool(O["split_call"]) + bool(O["typing_call"]), string(call(E["t_why"]), 80)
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
    w(ctx, app); w(ctx + 8, 0x55 << 32 | 0x44); w(app - 8, 2**64 - 1)
    handlers[B + O["theme_rail"]] = lambda: got.append([R(r) for r in ARG]) or 7
    sp = STACK + 0x180000; mu.reg_write(UC_X86_REG_RSP, sp)
    for r, v in zip(ARG, (11, 12, ctx, 14)): mu.reg_write(r, v)
    mu.emu_start(B + O["theme_call"], B + O["theme_call"] + 5, count=100); assert got == [[11, 12, ctx, 14]] and R(UC_X86_REG_RAX) == 7 and R(UC_X86_REG_RSP) == sp
    assert q(call(E["t_app"])) == app and q(call(E["t_view"])) == 0x55 << 32 | 0x44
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
alt, third = O["page_alt"], O["page_mods"]; tabs = [p for p in pages(native_table, last // 0x40) if not alt or p != alt] + [0] + [third] * bool(third) + [alt] * bool(alt)
step(O["page_sec_lea1"], 3, rsi=last); assert R(UC_X86_REG_RAX) != q(native_table + last + 0x30) and list(mu.mem_read(R(UC_X86_REG_RAX), R(UC_X86_REG_RCX))) == tabs
step(O["page_sec_lea2"], 1); t1 = R(UC_X86_REG_RAX); step(O["page_sec_lea3"], 1); assert t1 == R(UC_X86_REG_R12) and t1 != native_table
for i in range(O["page_section_count"]):
    assert mu.mem_read(t1 + i * 0x40, 0x30) == mu.mem_read(native_table + i * 0x40, 0x30)
    assert pages(t1, i) == (tabs if i * 0x40 == last else [p for p in pages(native_table, i) if not third or p != third])
if third:  # the cog's menu reads the same sections; opening the tab does what opening page 0 does
    step(O["page_menu_lea"], 1); assert R(UC_X86_REG_R13) == t1
    step(O["page_mods_load"], 1); assert R(UC_X86_REG_RIP) == B + O["page_load"]
def icon(p): step(O["page_icon_lea"], 2, rax=p); return R(UC_X86_REG_RSI) & 0xffff
assert icons[icon(0)] == "PuzzlePiece" and all(icon(p) == struct.unpack("<H", mu.mem_read(B + O["page_icons"] + 2 * p, 2))[0] for p in range(1, O["page_count"]) if p not in (alt, third or alt))
assert not alt or icons[icon(alt)] == "PaintPalette"
assert not third or icons[icon(third)] == "Wrench"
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
    if third:
        call(fl, label, third); assert shared(label) == "Mods", shared(label)
        assert call(ff, third, 0) & 255 == 1 and call(ff, third, 2**64 - 1) & 255 == 1
    # every other page: same answer as Discord's own code, whatever the flags
    ask = lambda: [call(ff, p, f) & 255 for p in range(1, O["page_count"]) if p not in (alt, third or alt) for f in (0, 1, 2**64 - 1, *(1 << b | o for b in range(0, 64, 8) for o in (0, 1)))]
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
    call(E["t_page_themes"]); call(E["t_page_mods"])
    for start, want in (*[(O["page_mods_case"], ["Mods", "Salmon"])] * bool(third), (O["page_alt_case"], ["Themes (1 active)", "One", "by me"]), (O["page_case"], ["BetterPhoenix 1.0", "Été 🐟!", "a rather long line, longer than an inline string"])):
        seen.clear(); mu.reg_write(UC_X86_REG_RSP, frame - 0x400); mu.reg_write(UC_X86_REG_RBP, frame); mu.reg_write(UC_X86_REG_RSI, out)
        mu.emu_start(B + start, B + O["page_call"] + 5, count=2000000)
        assert R(UC_X86_REG_RIP) == B + O["page_call"] + 5 and texts() == want, seen
        if O["btn_new"] and want[0] == "Mods":
            x = [x for x in seen if isinstance(x, tuple) and x[0] == "button"]; assert [b[1:4] for b in x] == [("bp-mod-off-saumons", "Disable", 1)]
            call(q(x[0][5] + 0x28), x[0][4] + 16, 0, 0, 0); assert string(call(E["t_action"]), 15) == "mod-off|saumons"
            print("Mods tab: section, icon, label, visibility, opening, menu, content, click: OK")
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
if not third: print("no Mods tab for this version")

# Cards: the tree of elements, read back from the styles Discord's own functions and ours have written
def cards_test():
    f32 = lambda p: struct.unpack("<f", mu.mem_read(p, 4))[0]; u32 = lambda p: struct.unpack("<I", mu.mem_read(p, 4))[0]
    kids, items = {}, []; key = lambda d: q(d + 8)  # a div owns one block of memory, wherever it is moved
    def length(p): k = u32(p); return None if k > 2 else (f32(p + 4), ("px", "", "%")[k])
    def color(p):
        h, s, l, a = struct.unpack("<4f", mu.mem_read(p, 16)); assert all(0 <= x <= 1 for x in (h, s, l, a))
        return [round(x * 255) for x in colorsys.hls_to_rgb(h, l, s)] + [round(a, 2)]
    def item(x): items.append(x); return len(items) - 1
    def any2():
        d = R(ARG[1]); s = q(key(d) + 0x448); p = s + O["st_background"]; n = {"children": [items[i] for i in kids.get(key(d), [])]}
        if u32(p + 4) != 2:
            assert u32(p) in (0, 1) and u32(p + 4) == 0
            n["background"] = [color(p + 8)] if not u32(p) else [f32(p + 0x18), color(p + 0x1c), f32(p + 0x2c), color(p + 0x30), f32(p + 0x40)]
        if u32(s + O["st_border_color"]): n["border"] = [length(s + O["st_border"]), color(s + O["st_border_color"] + 4)]; assert len({q(s + O["st_border"] + 8 * i) for i in range(4)}) == 1
        for k, f, c in (("size", "st_size", 2), ("least", "st_least", 1), ("grow", "st_grow", 1), ("shrink", "st_shrink", 1), ("basis", "st_basis", 1), ("padding", "st_padding", 4), ("radius", "st_radius", 1)):
            v = [length(s + O[f] + 8 * i) for i in range(c)]
            if any(v): n[k] = v
        n["flex"], n["column"], n["gap"] = (mu.mem_read(s + flags[0], 1)[0], mu.mem_read(s + flags[1], 1)[0], length(s + flags[2]))
        n["align"], n["justify"] = mu.mem_read(s + O["st_align"], 1)[0], mu.mem_read(s + O["st_align"] + 3, 1)[0]
        w(R(ARG[0]), item(n)); return R(ARG[0])
    def text2(): i = item({"text": shared(R(ARG[2])), "style": R(ARG[1]) & 0xffff}); mu.mem_write(R(ARG[0]), bytes(0x328)); w(R(ARG[0]), i); return R(ARG[0])
    def cut2(): b = bytes(mu.mem_read(R(ARG[1]), 0x328)); items[q(R(ARG[1]))]["cut"] = True; mu.mem_write(R(ARG[0]), b); return R(ARG[0])
    def child2():
        t = R(ARG[2]); i = q(t); items[i]["ink"] = [u32(t + 0x2d8), u32(t + 0x2dc)]; d = bytes(mu.mem_read(R(ARG[1]), 0x88)); kids.setdefault(key(R(ARG[1])), []).append(i)
        mu.mem_write(R(ARG[0]), d); return R(ARG[0])
    def push2(): kids.setdefault(key(R(ARG[0])), []).append(q(R(ARG[1]))); return 0
    def button2():
        b = R(ARG[1]); w(R(ARG[0]), item({"button": shared(b + 0x1e0), "id": shared(b + 0x1b8 + 8), "look": mu.mem_read(b + 0x357, 1)[0], "click": [q(b + 0x2e8), q(b + 0x2f0)]})); return R(ARG[0])
    mine = {"page_any": any2, "page_text": text2, "text_cut": cut2, "page_child": child2, "div_push": push2, "btn_any": button2}
    old = {k: handlers.get(B + O[k]) for k in mine}; handlers.update({B + O[k]: f for k, f in mine.items()})
    call(E["t_page_cards"]); pages = {}
    for name, start in (("mods", O["page_mods_case"]), ("themes", O["page_alt_case"])):
        kids.clear(); items.clear(); mu.reg_write(UC_X86_REG_RSP, frame - 0x400); mu.reg_write(UC_X86_REG_RBP, frame); mu.reg_write(UC_X86_REG_RSI, out)
        mu.emu_start(B + start, B + O["page_call"] + 5, count=8000000); assert R(UC_X86_REG_RIP) == B + O["page_call"] + 5
        pages[name] = items[-1]
    for k, f in old.items(): handlers.pop(B + O[k]); f and handlers.update({B + O[k]: f})
    if "BP_CARDS" in os.environ: json.dump(pages, open(os.environ["BP_CARDS"], "w"))  # to look at them, see reverse/
    def walk(n): return [n] + [x for c in n.get("children", []) for x in walk(c)]
    def words(n): return [x["text"] for x in walk(n) if "text" in x]
    top, tools, grid = pages["mods"]["children"]
    banner = top["children"][0]; assert words(banner)[0] == "Mods" and banner["background"] == [120, [0x47, 0x52, 0xc4, 1], 0, [0xa2, 0x1c, 0xaf, 1], 1] and banner["radius"] == [(16, "px")]
    assert [b["button"] for b in walk(tools) if "button" in b] == ["Open the folder"]
    lines = grid["children"]; assert [len(l["children"]) for l in lines] == [2, 2, 2] and not lines[2]["children"][1]["children"]  # five mods, the last one alone
    cards = [c for l in lines for c in l["children"]][:5]
    for c in cards + [lines[2]["children"][1]]: assert c["grow"] == c["shrink"] == [(1, "")] and c["basis"] == [(0, "%")] and c["least"] == [(0, "px")] and c["padding"] == [(14, "px")] * 4  # same width
    assert [words(c)[0] for c in cards] == ["G", "I", "M", "R", "é"] and words(cards[0])[1:] == ["Game Activity Toggle", "v1.0.0 by SaumonDeLuxe", "A button next to the microphone that shows or hides the game you are playing.", "Running"]
    assert [len(c["background"]) for c in cards] == [5, 1, 5, 1, 5]; tiles = [c["children"][0]["children"][0] for c in cards]
    assert all(t["size"] == [(40, "px")] * 2 and t["children"][0]["ink"] == [10, 0xffffffff] for t in tiles) and len({str(t["background"]) for t in tiles}) == 5
    b = [x for c in cards for x in walk(c) if "button" in x]; assert [x["button"] for x in b] == ["Disable", "Enable", "Disable", "Disable", "Disable"]
    call(q(b[1]["click"][1] + 0x28), b[1]["click"][0] + 16, 0, 0, 0); assert string(call(E["t_action"]), 24) == "mod-on|_invisible-typing"
    top, tools, grid = pages["themes"]["children"]; pair, alone, *rows = grid["children"]
    view = pair["children"][0]["children"][0]; assert view["background"][1] == [0x10, 0x13, 0x18, 1] and view["children"][0]["background"] == [[0x27, 0x80, 0xe6, 1]]
    assert [[x["button"] for x in walk(c) if "button" in x] for c in pair["children"]] == [["Disable", "Edit", "Delete"], ["Enable", "Edit", "Delete"]]
    assert [r["children"][0].get("background", [0] * 5)[1::2] for r in rows] == [[[0x27, 0x80, 0xe6, 1]] * 2, [[0x10, 0x13, 0x18, 1]] * 2, [0, 0]] and words(rows[2]) == ["Picture behind Discord", "Picture of the theme"]
    print("cards: banner, two per line, colours, borders, texts, buttons, click, theme preview, settings: OK")
if O["st_background"] and third and alt: cards_test()
elif O["btn_new"] and third:  # unknown styles: the same thing in plain lines
    # lists this long grow with Discord's allocator, which is not here: only what is drawn is checked
    handlers[B + O["div_push"]] = lambda: 0; handlers[B + O["page_child"]] = lambda: mu.mem_write(R(ARG[0]), bytes(mu.mem_read(R(ARG[1]), 0x88))) or R(ARG[0])
    call(E["t_page_cards"]); seen.clear(); mu.reg_write(UC_X86_REG_RSP, frame - 0x400); mu.reg_write(UC_X86_REG_RBP, frame); mu.reg_write(UC_X86_REG_RSI, out)
    mu.emu_start(B + O["page_mods_case"], B + O["page_call"] + 5, count=8000000); lines = texts()
    assert lines[0] == "Mods" and "Game Activity Toggle (enabled)" in lines and "v1.0.0 by SaumonDeLuxe. Disabled" in lines and len([x for x in seen if x[0] == "button"]) == 6, lines
    del handlers[B + O["div_push"]], handlers[B + O["page_child"]]; print("cards: plain lines instead: OK")

# ---- activity setting. Reading runs Discord's own code on settings made here; the lock and the writer are replaced.
def activity_test():
    app, entry, state, loc = q(call(E["t_app"])), alloc(0x100), alloc(0x10000), B + O["page_loc"]; settings = state + O["act_state"]; log = []
    mu.mem_write(entry + O["act_id"], struct.pack("<Q", 0x1234567890))
    handlers[B + O["act_session"]] = lambda: log.append(("account", R(ARG[0]) & 0xffffffff, R(ARG[1]) & 0xffffffff, R(ARG[2]))) or entry
    def lock(): assert [R(ARG[1]), R(ARG[2])] == [entry + O["act_client"], loc]; w(R(ARG[0]), state); log.append("lock"); return R(ARG[0])
    handlers[B + O["act_lock"]] = lock
    handlers[B + O["act_unlock"]] = lambda: log.append("unlock" if q(R(ARG[0])) == state else "wrong guard") or 0
    read = lambda: struct.unpack("<i", struct.pack("<I", call(E["t_activity"]) & 0xffffffff))[0]
    # the byte is the one written by the setter of status.show_current_game, see the locator
    jump = [a for a in range(B + O["act_read"], B + O["act_read"] + 0x30) if mu.mem_read(a, 3) == b"\x4c\x8d\x0d"][0]
    table = jump + 7 + struct.unpack("<i", mu.mem_read(jump + 3, 4))[0]; case = table + struct.unpack("<i", mu.mem_read(table + 4 * O["act_key"], 4))[0]
    absent, flag = (struct.unpack("<I", mu.mem_read(case + k, 4))[0] for k in (2, 12))
    who = ("account", 0x44, 0x55, app)
    assert read() == 0 and log == [who, "lock", "unlock"], log
    mu.mem_write(settings + flag, b"\1"); assert read() == 1
    mu.mem_write(settings + flag, b"\0"); mu.mem_write(settings + absent, struct.pack("<I", 2)); assert read() == 1  # never set: shared
    written = []
    def write():
        sp = R(UC_X86_REG_RSP); written.append((string(R(ARG[0]), R(ARG[1])), q(R(ARG[2])), mu.mem_read(R(ARG[2]) + 8, 1)[0], R(ARG[3]), q(sp + 0x28), q(sp + 0x30))); return 0
    handlers[B + O["act_set"]] = write
    handlers[B + O["act_second"]] = lambda: 0x77 if R(ARG[0]) == entry + O["act_client"] else 0
    for v in (0, 1): assert call(E["t_set_activity"], v) & 255 == 1
    assert written == [("status.show_current_game", 1 << 63 | 1, v, 0x1234567890, 0x77, app) for v in (0, 1)], written
    # Discord busy, then nobody signed in: nothing is touched
    log.clear(); w(app - 8, 1); assert read() == -1 and call(E["t_set_activity"], 1) & 255 == 0 and not log; w(app - 8, 0)
    handlers[B + O["act_session"]] = lambda: 0
    assert read() == -1 and call(E["t_set_activity"], 1) & 255 == 0 and not log and len(written) == 2
    for f in ("session", "lock", "unlock", "set", "second"): del handlers[B + O["act_" + f]]
    print("activity: read, write, busy, signed out: OK")
if O["act_set"]: activity_test()
else: print("no activity setting for this version")

# ---- mark every server as read. The table of servers is filled with Discord's own hashes, and read again by its own code;
# the lock and the four steps that need a whole state are replaced, to check what they are given.
def servers_test():
    app, entry, state, loc = q(call(E["t_app"])), alloc(0x100), alloc(0x10000), B + O["page_loc"]; client = entry + O["act_client"]
    core = state + 0x10; table, size = core + O["read_map"], O["read_entry"]; log = []; busy = [entry]
    def near(sig, start, n):  # the only place where these bytes are, None = any
        mem = bytes(mu.mem_read(start, n)); r = [i for i in range(n - len(sig)) if all(s is None or mem[i + k] == s for k, s in enumerate(sig))]; assert len(r) == 1, r; return start + r[0]
    sig = lambda s: [None if x == "?" else int(x, 16) for x in s.split()]
    follow = lambda a: a + 5 + struct.unpack("<i", mu.mem_read(a + 1, 4))[0]
    pick = follow(near(sig("48 8D 4D ? 49 89 D8 4D 89 F1 E8"), B + O["read_collect"], 0xa0) + 10)
    chain = follow(near(sig("48 8D 4D ? 48 8D 55 ? E8"), pick, 0x80) + 8); step1 = follow(near(sig("48 89 D1 E8"), chain, 0x40) + 3)
    find = follow(near(sig("49 8B 57 50 4C 8B 00 48 8D 4D ? E8"), step1, 0x90) + 11)
    hashed = follow(near(sig("4C 89 FA E8"), find, 0x80) + 3); found = near(sig("48 8D 86"), find, 0x180)
    def fill(ids, places):
        groups = alloc(places * size + places + 16) + places * size; k = alloc(8); at = {}; state_of = [0x80 if p % 5 == 3 else 0xff for p in range(places)]  # deleted, or empty
        for i in ids:
            w(k, i); h = call(hashed, q(table + 0x20), k); p, step = h % places, 0
            while not (free := [x % places for x in range(p, p + 16) if state_of[x % places] == 0xff]): step += 16; p = (p + step) % places
            p = free[0]; state_of[p] = h >> 57
            w(groups - (p + 1) * size, i); at[i] = groups - p * size
        mu.mem_write(groups, bytes(state_of + state_of[:16]))
        w(table, groups); w(table + 8, places - 1); w(table + 16, places); w(table + 24, len(ids)); return at
    w(table + 0x20, 0x1122334455667788); servers = [(1 << 60) + 977 * i * i + i for i in range(1, 91)]; at = fill(servers, 128)
    for i in servers + [5, 1 << 61]:  # Discord finds each one where we put it, and not the others
        sp = STACK + 0x180000 - 8; mu.reg_write(UC_X86_REG_RSP, sp)
        for r, v in zip(ARG, (alloc(64), core, i)): mu.reg_write(r, v)
        mu.emu_start(find, found, count=100000); assert R(UC_X86_REG_RIP) == found and R(UC_X86_REG_RSI) == at.get(i, 0)
    handlers[B + O["act_session"]] = lambda: busy[0]
    def lock(): assert [R(ARG[1]), R(ARG[2])] == [client, loc]; w(R(ARG[0]), state); log.append("lock"); return R(ARG[0])
    handlers[B + O["act_lock"]] = lock
    handlers[B + O["act_unlock"]] = lambda: log.append("unlock" if q(R(ARG[0])) == state else "wrong guard") or 0
    handlers[B + O["read_now"]] = lambda: 0x1234 if R(ARG[0]) == client else 0
    entries, events = 0x5550, 0x6660
    def collect():
        out, what = R(ARG[0]), R(ARG[2]); assert [R(ARG[1]), R(ARG[3])] == [client, loc] and q(q(what + 16)) == 0x1234
        log.append(sorted(q(q(what) + 8 * i) for i in range(q(what + 8))))
        for i, v in enumerate((9, entries, 7, 4, events, 2)): w(out + 8 * i, v)
        return out
    handlers[B + O["read_collect"]] = collect
    handlers[B + O["read_notify"]] = lambda: log.append(("notify", R(ARG[0]), *(q(R(ARG[1]) + 8 * i) for i in range(3)))) or 0
    handlers[B + O["read_send"]] = lambda: log.append(("send", R(ARG[0]), R(ARG[1]), R(ARG[2]))) or 0
    handlers[B + O["read_free"]] = lambda: log.append(("free", *(q(R(ARG[0]) + 8 * i) for i in range(3)))) or 0
    # operator new and delete of our DLL are malloc and free
    go = lambda: struct.unpack("<i", struct.pack("<I", call(E["t_servers"]) & 0xffffffff))[0]
    assert go() == 7 and log == ["lock", "unlock", sorted(servers), ("notify", client, 4, events, 2), ("send", client, entries, 7), ("free", 9, entries, 7)], log
    # no server; a table that does not add up; Discord busy; nobody signed in: nothing is sent
    log.clear(); w(table + 24, 0); assert go() == 0 and log == ["lock", "unlock"]
    for off, v in ((24, 91), (24, 200), (8, 126), (8, 2**40 - 1), (0, 0)): fill(servers, 128); w(table + off, v); log.clear(); assert go() == -1 and log == ["lock", "unlock"], (off, v)
    log.clear(); w(app - 8, 1); assert go() == -1 and not log; w(app - 8, 0); busy[0] = 0; assert go() == -1 and not log
    for f in ("act_session", "act_lock", "act_unlock", "read_now", "read_collect", "read_notify", "read_send", "read_free"): del handlers[B + O[f]]
    print("servers: found by Discord, listed, marked as read, refused: OK")
if O["read_send"]: servers_test()
else: print("servers cannot be marked as read in this version")

# Discord's allocator is Windows' heap, for strings and long lists of children
pe.parse_data_directories([1]); heap_calls = {b"GetProcessHeap": lambda: 1, b"HeapAlloc": lambda: alloc(R(ARG[2])), b"HeapFree": lambda: 1, b"HeapReAlloc": lambda: grown(R(ARG[2]), R(ARG[3]))}
def grown(old, n): new = alloc(n); mu.mem_write(new, bytes(mu.mem_read(old, n))); return new
for i in (i for e in pe.DIRECTORY_ENTRY_IMPORT for i in e.imports if i.name in heap_calls):
    t = TRAP + 0x8000 + 16 * len(handlers); handlers[t] = heap_calls[i.name]; w(i.address, t)

# ---- tooltip of a server. Discord's own code finds the owner and the channels, and makes the column.
def details_test():
    app, state, loc = q(call(E["t_app"])), alloc(0x10000), B + O["page_loc"]; core = state + 0x10; ID, OWNER = 81384788765712384 << 2, 0x1234567890
    follow = lambda a: a + 5 + struct.unpack("<i", mu.mem_read(a + 1, 4))[0]
    def table(at, get, size, key, ids):  # Discord's ordered table: entries, then { id, position } in groups like those of the servers
        find = follow(B + O[get] + 8); code_ = bytes(mu.mem_read(find, 0x60)); i = code_.index(b"\x48\x8b\x49\x58\xe8"); hashed = follow(find + i + 4)
        places = 64; groups = alloc(places * 16 + places + 16) + places * 16; used = [0xff] * places; data = alloc(size * len(ids)); k = alloc(8)
        w(at + 0x58, 0x1122334455667788)
        for n, x in enumerate(ids):
            w(k, x); h = call(hashed, 0x1122334455667788, k); p, step = h % places, 0
            while not (free := [y % places for y in range(p, p + 16) if used[y % places] == 0xff]): step += 16; p = (p + step) % places
            p = free[0]; used[p] = h >> 57; w(groups - (p + 1) * 16, x); w(groups - (p + 1) * 16 + 8, n); w(data + n * size + key, x)
        mu.mem_write(groups, bytes(used + used[:16]))
        for o, x in ((0x28, data), (0x30, len(ids)), (0x38, groups), (0x40, places - 1), (0x50, len(ids))): w(at + o, x)
        return data
    kinds = {1000: 0, 1001: 4, 1002: 2, 1003: 11, 1004: 15, 1005: 5, 1006: 19}
    data = table(core + O["chan_map"], "chan_get", 0xc0, 0x58, list(kinds))
    for n, x in enumerate(kinds.values()): mu.mem_write(data + n * 0xc0 + O["chan_type"], struct.pack("<H", x))
    user = table(core + O["user_map"], "user_get", 0x90, 0x28, [5, OWNER, 7]) + 0x90
    def shared_text(at, s): b = s.encode(); p = alloc(len(b) + 16); w(p, 1); w(p + 8, 1); mu.mem_write(p + 16, b); w(at, p); w(at + 8, len(b))
    shared_text(user + 0x18, "saumon_42")
    size = O["read_entry"]; groups = alloc(4 * size + 20) + 4 * size; mu.mem_write(groups, b"\xff\x22\x80\x33" * 5); entry = groups - 2 * size; w(groups - 4 * size, 99); w(entry, ID)
    for i, x in enumerate((groups, 3, 1, 2)): w(core + O["read_map"] + 8 * i, x)
    channels, roles, language = alloc(16 * 8), alloc(0x40), alloc(16); mu.mem_write(language, b"pt-BR")
    for i, x in enumerate([*kinds, 4242]): w(channels + 16 * i, 1); w(channels + 16 * i + 8, x)  # the last one is not known
    w(roles + 0x28, 13)
    def fill():
        w(entry + O["srv_owner"], OWNER); mu.mem_write(entry + O["srv_boosts"], struct.pack("<II", 1, 7)); w(entry + O["srv_members"], 1); w(entry + O["srv_members"] + 8, 807)
        w(entry + O["srv_joined"], 1); w(entry + O["srv_joined"] + 8, 1600000000123); w(entry + O["srv_roles"], roles); w(entry + O["srv_channels"], channels); w(entry + O["srv_channels"] + 8, 8)
        for i, x in enumerate((8, language, 5)): w(entry + O["srv_locale"] + 8 * i, x)
    fill(); closure = alloc(0x50); w(closure + O["tip_server"], ID); log, answer = [], [None]
    # the patched instruction gives our copy of the table
    mu.emu_start(B + O["tip_lea"], B + O["tip_lea"] + 7, count=1); ours, theirs = ([q(t + 8 * i) for i in range(6)] for t in (R(UC_X86_REG_RDX), B + O["tip_table"]))
    assert ours[:3] == theirs[:3] and ours[4] == ours[5] != theirs[4] and len({*ours, *theirs}) == 7 and ours[1:3] == [0x50, 8], (ours, theirs)
    def lock(): assert [R(ARG[1]), R(ARG[2])] == [closure + O["tip_client"], loc]; w(R(ARG[0]), state); log.append("lock"); return R(ARG[0])
    handlers[B + O["act_lock"]] = lock; handlers[B + O["act_unlock"]] = lambda: log.append("unlock" if q(R(ARG[0])) == state else "wrong guard") or 0
    def native():
        assert [R(r) for r in ARG[1:]] == [closure, 0x22, 0x33]; log.append("native"); o = R(ARG[0])
        if answer[0] is None: w(o, 0); return o
        return element(answer[0])
    handlers[theirs[4]] = native; handlers[theirs[0]] = lambda: log.append("freed") or 0
    def show(slot=5):
        seen[:] = [None]; log.clear(); o = alloc(32); assert call(ours[slot], o, closure, 0x22, 0x33) == o
        column = seen[-1] if isinstance(seen[-1], bytes) else None
        if column: assert q(o) == len(seen) - 1
        return column, [x[1] for x in seen if isinstance(x, tuple)], q(o)
    def count(d): n = struct.unpack_from("<Q", d, 0x80)[0]; return n if n <= 2 else children(d)
    created = (ID >> 22) + 1420070400000
    assert show() == (None, [], 0) and log == ["native"]  # no mod: Discord's own answer, nothing is read
    call(E["t_details"], 0, 8); expected = ["owner=saumon_42.", "created=@%d." % created, "joined=@1600000000123.", "members=807.", "channels=4.", "roles=12.", "boosts=7.", "language=<pt-BR>."]
    column, lines, _ = show(); print("  ", *lines); assert lines == expected and count(column) == 8 and log == ["lock", "unlock", "native"]
    assert all(x[0] == 15 and x[2] == loc for x in seen if isinstance(x, tuple)); kept = heap[0]
    answer[0] = "Discord's own lines"; column, lines, _ = show(3); assert lines == expected and count(column) == 9 and seen[1] == answer[0] and log == ["lock", "unlock", "native", "freed"]
    disp, direc = (struct.unpack("<I", mu.mem_read(B + O[n] + 0x31, 4))[0] for n in ("page_flex", "page_col")); style = q(struct.unpack_from("<Q", column, 8)[0] + 0x448)
    assert [mu.mem_read(style + x, 1)[0] for x in (disp, direc)] == [1, 1]
    shared_text(user + 0x30, "Saumon \u00e9 \U0001f41f"); assert show()[1][0] == "owner=Saumon \u00e9 \U0001f41f."  # the display name, when there is one
    call(E["t_details"], 3, 2); assert show()[1] == ["members=807.", "channels=4."]; call(E["t_details"], 0, 8)
    # nothing known, or nothing to say: no line, and Discord's own answer still there
    w(entry + O["srv_owner"], 6); mu.mem_write(entry + O["srv_boosts"], struct.pack("<II", 0, 7)); w(entry + O["srv_members"], 0); w(entry + O["srv_joined"], 0); w(roles + 0x28, 1); w(entry + O["srv_channels"] + 8, 0); w(entry + O["srv_locale"], -1)
    column, lines, _ = show(); assert lines == expected[1:2] and count(column) == 2; fill(); mu.mem_write(language, b"en-US"); assert show()[1][-1] == "boosts=7."
    w(closure + O["tip_server"], ID + 1); column, lines, _ = show(); assert not lines and count(column) == 1 and log == ["lock", "unlock", "native"]
    call(E["t_details"], 0, 0); assert show()[0] is None and log == ["native"]
    for f in (B + O["act_lock"], B + O["act_unlock"], theirs[4], theirs[0]): del handlers[f]
    print("tooltip of a server: owner, dates, counts, language, order, nothing to say, no mod: OK")
if O["tip_lea"]: details_test()
else: print("nothing can be added to the tooltips of the servers in this version")

# ---- typing notices. Discord's own code decides, from the text; the call that reaches it is the patched one.
def typing_test():
    state, txt, sp = alloc(0x40), text("salut")[0], STACK + 0x180000
    def due(length, now, forced=0):  # as the function around the call prepares it
        mu.reg_write(UC_X86_REG_RSP, sp); w(sp + 0x20, 0); w(sp + 0x28, now)
        for r, v in zip(ARG, (state, forced, txt, length)): mu.reg_write(r, v)
        mu.emu_start(B + O["typing_call"], B + O["typing_call"] + 5, count=5000)
        assert R(UC_X86_REG_RSP) == sp and R(UC_X86_REG_RIP) == B + O["typing_call"] + 5; return R(UC_X86_REG_RAX) & 1
    empty = lambda: q(state) == 0 and q(state + 0x10) == 0
    T = 1000000
    assert due(5, T) == 1 and not empty() and due(5, T + 1000) == 0 and not empty()  # as before: once every 8 seconds
    call(E["t_quiet"], 1); assert due(5, T + 9000) == 0 and empty()
    assert due(5, T + 30000) == 0 and due(5, T + 30000, 1) == 0 and due(0, T + 30000) == 0 and empty()
    call(E["t_quiet"], 0); assert due(5, T + 30001) == 1 and not empty() and due(0, T + 30002) == 0 and empty()  # at once, then as before
    print("typing notices: shown, hidden, shown again: OK")
if O["typing_call"]: typing_test()
else: print("typing notices cannot be hidden in this version")

def small_button():
    b = R(ARG[1]); at = lambda o, f: struct.unpack(f, mu.mem_read(b + o, struct.calcsize(f)))[0]
    return element(("account", shared(b + 0x1b8 + 8), shared(b + 0x1e0), icons[at(0x33a, "<H")], at(0x33c, "B"), at(0x350, "B"), at(0x357, "B"), q(b + 0x2e8), q(b + 0x2f0)))

# ---- small buttons above the server list. Discord's own code makes the divs and writes the styles; the list itself is replaced.
def top_test():
    handlers[B + O["btn_any"]] = small_button; list_ = alloc(0x88); call(B + O["div_new"], list_, B + O["page_loc"]); native = bytes(mu.mem_read(list_, 0x88))
    draw = B + O["rail_call"] + 5 + struct.unpack("<i", old_rail)[0]; got = []
    def rail(): got.append([R(r) for r in ARG[1:]]); mu.mem_write(R(ARG[0]), native); return R(ARG[0])
    handlers[draw] = rail
    def style(d, o, f): return struct.unpack(f, mu.mem_read(q(struct.unpack_from("<Q", d, 8)[0] + 0x448) + o, struct.calcsize(f)))
    def kids(d):  # up to two children are stored in the div itself
        n = struct.unpack_from("<Q", d, 0x80)[0]; n, data = (n, d[0x40:0x80]) if n <= 2 else (struct.unpack_from("<Q", d, 0x48)[0], None)
        if data is None: data = bytes(mu.mem_read(struct.unpack_from("<Q", d, 0x40)[0], n * 0x20))
        return [seen[struct.unpack_from("<Q", data, i * 0x20)[0]] for i in range(n)]
    def show():  # element 0 would be a null pointer, which means no child
        seen[:] = [None]; got.clear(); o = alloc(0x88); sp = STACK + 0x180000; mu.reg_write(UC_X86_REG_RSP, sp)
        for r, v in zip(ARG, (o, 0x11, 0x22, 0x33)): mu.reg_write(r, v)
        mu.emu_start(B + O["rail_call"], B + O["rail_call"] + 5, count=5000000)
        assert R(UC_X86_REG_RIP) == B + O["rail_call"] + 5 and R(UC_X86_REG_RSP) == sp and R(UC_X86_REG_RAX) == o and got == [[0x11, 0x22, 0x33]]; return bytes(mu.mem_read(o, 0x88))
    def add(l, icon, danger): p, n = text(l); return call(E["t_top_add"], p, n, icons.index(icon), danger) & 0xffffffff
    assert show() == native and seen == [None]  # no button: Discord's own list
    disp, direc = (struct.unpack("<I", mu.mem_read(B + O[n] + 0x31, 4))[0] for n in ("page_flex", "page_col")); just = struct.unpack("<I", mu.mem_read(B + O["div_center"] + 0x25, 4))[0]
    size = struct.unpack("<I", mu.mem_read(B + O["div_full"] + 0x30, 4))[0]; full = lambda d: style(d, size, "<IfIf") == (2, 1.0, 2, 1.0)
    a = add("Read \u00e9", "DoubleCheckmark", 0); assert a >> 31 == 1
    out = show(); lines = kids(out); assert full(out) and style(out, disp, "B") == style(out, direc, "B") == (1,) and len(lines) == 2
    top, rest = lines; assert kids(rest) == [native] and full(rest) and style(rest, size + 0x18, "<If") == (0, 0.0)  # the list, whole, below
    assert style(top, disp, "B") == (1,) and style(top, just, "B") == (4,) and not full(top); (b,) = kids(top); assert b[2:7] == ("Read \u00e9", "DoubleCheckmark", 1, 0, 8)
    def click(e): call(q(e[8] + 0x28), e[7] + 16, 0, 0, 0); return call(E["t_clicked"]) & 0xffffffff
    assert click(b) == a; p, n = text("Sure?"); assert call(E["t_account_update"], a, p, n, icons.index("CircleQuestion"), 1) & 255 == 1
    (z,) = kids(kids(show())[0]); assert z[2:7] == ("Sure?", "CircleQuestion", 1, 0, 3) and z[1] != b[1] and click(z) == a
    more = [add("n%d" % i, "Star", 0) for i in range(6)]; assert sum(map(bool, more)) == 3
    lines = kids(show()); assert [len(kids(x)) for x in lines] == [2, 2, 1] and [click(k) for x in lines[:2] for k in kids(x)] == [a, *more[:3]] and kids(lines[2]) == [native]
    if O["row_append"]: assert call(E["t_account_add"], p, n, 0, 0) & 0xffffffff not in (0, a, *more) and [len(kids(x)) for x in kids(show())] == [2, 2, 1]; call(E["t_account_remove"], more[2] + 1)
    for i in (a, *more[:3]): call(E["t_account_remove"], i)
    assert show() == native; del handlers[draw]; print("top of the server list: one small button, look, click, two per line, 4 at most, list untouched: OK")
if O["rail_call"]: top_test()
else: print("no small buttons above the server list for this version")

# ---- buttons next to the microphone. Discord's own code makes the component, the row of buttons and the buttons.
def account_test():
    ROW, MIC, NODE = 0x1110, 0x2220, 0x3330; log, parts = [], []
    handlers[B + O["node_new"]] = lambda: NODE
    handlers[B + O["row_child"]] = lambda: log.append(("child", R(ARG[0]), R(ARG[1]))) or R(ARG[0])
    def push(): parts.append(bytes(mu.mem_read(R(ARG[1]), 0x168))); log.append(("component", R(ARG[0]))); return R(ARG[0])
    handlers[B + O["node_push"]] = push
    handlers[B + O["btn_any"]] = small_button
    def draw_row():
        log.clear(); parts.clear(); mu.reg_write(UC_X86_REG_RSP, STACK + 0x180000)
        mu.reg_write(UC_X86_REG_RCX, ROW); mu.reg_write(UC_X86_REG_RDX, MIC)
        mu.emu_start(B + O["row_append"], B + O["row_append"] + 5, count=2000000)
        assert R(UC_X86_REG_RIP) == B + O["row_append"] + 5 and R(UC_X86_REG_RAX) == ROW and R(UC_X86_REG_RSP) == STACK + 0x180000
        if not parts: assert log == [("child", ROW, MIC)]; return []
        assert log == [("component", ROW), ("child", ROW, MIC)]  # ours, then the microphone, as before
        # the closure is somewhere in the component: count, count, then what it gets
        words = struct.unpack("<45Q", parts[0]); inside = lambda a: S <= a < S + ps.OPTIONAL_HEADER.SizeOfImage
        rc, table = next((a, t) for a, t in zip(words, words[1:]) if inside(t) and HEAP <= a < HEAP + 0x400000)
        assert q(rc) == q(rc + 8) == 1 << 40 and q(table + 8) == q(table + 16) == 8
        found = []
        for slot in (3, 4, 5):
            seen.clear(); out = alloc(64); assert call(q(table + 8 * slot), out, rc + 16, 0, 0) == out
            found.append([x for x in seen if isinstance(x, tuple)]); assert len([x for x in seen if isinstance(x, bytes)]) == 1
        assert found[0] == found[1] == found[2]; return found[0]
    def add(l, icon, danger): p, n = text(l); return call(E["t_account_add"], p, n, icons.index(icon), danger) & 0xffffffff
    assert draw_row() == []  # no button: Discord's own row
    a = add("Hide \u00e9", "GameController", 0); b = add("B", "Star", 1); assert a >> 31 == b >> 31 == 1 and a != b
    x, y = draw_row(); print("  ", x[1:7], y[1:7])
    assert x[2:7] == ("Hide \u00e9", "GameController", 1, 1, 8) and y[2:7] == ("B", "Star", 1, 1, 3) and x[1] != y[1]
    def click(e): call(q(e[8] + 0x28), e[7] + 16, 0, 0, 0); return call(E["t_clicked"]) & 0xffffffff
    assert click(x) == a and click(y) == b
    p, n = text("Show"); assert call(E["t_account_update"], a, p, n, icons.index("Eye"), 1) & 255 == 1
    z = draw_row(); assert z[0][2:7] == ("Show", "Eye", 1, 1, 3) and z[0][1] != x[1] and click(z[0]) == a and click(x) == a
    call(E["t_account_remove"], a); z = draw_row(); assert len(z) == 1 and z[0][2] == "B" and click(z[0]) == b
    assert call(E["t_account_update"], a, p, n, 0, 0) & 255 == 0
    rest = [add("n%d" % i, "Star", 0) for i in range(12)]; assert sum(map(bool, rest)) == 7 and len(draw_row()) == 8
    for i in (b, *filter(None, rest)): call(E["t_account_remove"], i)
    assert draw_row() == []; print("account row: order, component, icon, look, click, 8 buttons at most: OK")
if O["row_append"]: account_test()
else: print("no buttons next to the microphone for this version")

# ---- lines above the microphone. Discord's own code makes the component, the divs, the texts and what cuts them.
def panel_test():
    CARD, ROW, NODE = 0x1110, 0x2220, 0x3330; log, parts, cuts = [], [], []
    handlers[B + O["node_new"]] = lambda: NODE
    handlers[B + O["row_child"]] = lambda: log.append(("child", R(ARG[0]), R(ARG[1]))) or R(ARG[0])
    def push(): parts.append(bytes(mu.mem_read(R(ARG[1]), 0x168))); log.append(("component", R(ARG[0]))); return R(ARG[0])
    handlers[B + O["node_push"]] = push; handlers[B + O["btn_any"]] = small_button
    def cut(): cuts.append(R(ARG[0]))  # then Discord's own code
    def child(): assert R(ARG[2]) == cuts[-1] and bytes(mu.mem_read(R(ARG[2]) + 0x280, 2)) == b"\2\2" and mu.mem_read(R(ARG[2]) + 0x28, 1) == b"\x18"
    handlers[B + O["text_cut"]] = cut; handlers[B + O["page_child"]] = child
    def style(d, o, f): return struct.unpack(f, mu.mem_read(q(struct.unpack_from("<Q", d, 8)[0] + 0x448) + o, struct.calcsize(f)))
    def kids(d):
        n = struct.unpack_from("<Q", d, 0x80)[0]; n, data = (n, d[0x40:0x80]) if n <= 2 else (struct.unpack_from("<Q", d, 0x48)[0], None)
        if data is None: data = bytes(mu.mem_read(struct.unpack_from("<Q", d, 0x40)[0], n * 0x20))
        return [seen[struct.unpack_from("<Q", data, i * 0x20)[0]] for i in range(n)]
    def show():
        log.clear(); parts.clear(); cuts.clear(); sp = STACK + 0x180000; mu.reg_write(UC_X86_REG_RSP, sp); mu.reg_write(UC_X86_REG_RCX, CARD); mu.reg_write(UC_X86_REG_RDX, ROW)
        mu.emu_start(B + O["panel_call"], B + O["panel_call"] + 5, count=2000000)
        assert R(UC_X86_REG_RIP) == B + O["panel_call"] + 5 and R(UC_X86_REG_RAX) == CARD and R(UC_X86_REG_RSP) == sp
        if not parts: assert log == [("child", CARD, ROW)]; return []
        assert log == [("component", CARD), ("child", CARD, ROW)]
        words = struct.unpack("<45Q", parts[0]); inside = lambda a: S <= a < S + ps.OPTIONAL_HEADER.SizeOfImage
        rc, table = next((a, t) for a, t in zip(words, words[1:]) if inside(t) and HEAP <= a < HEAP + 0x400000); assert q(rc) == q(rc + 8) == 1 << 40
        seen[:] = [None]; o = alloc(64); assert call(q(table + 40), o, rc + 16, 0, 0) == o; out = seen[q(o)]
        wide = lambda d: style(d, O["st_size"], "<If") == (2, 1.0)
        assert wide(out); lines = []
        for line in kids(out):
            words, *buttons = kids(line); assert wide(line) and style(line, O["st_align"], "B") == (4,) and style(line, O["st_padding"], "<IfIfIfIf") == (0, 8.0, 0, 8.0, 0, 0.0, 0, 12.0)
            assert style(words, O["st_grow"], "<IfIf") == (1, 1.0, 1, 1.0) and style(words, O["st_basis"], "<If") == (2, 0.0) and style(words, O["st_least"], "<If") == (0, 0.0)
            lines.append(buttons)
        return lines
    said = lambda: [x[:2] for x in seen if isinstance(x, tuple) and x[0] != "account"]
    names = ["SkipBackward", "Pause", "SkipForward", "Star", "Eye", "Gift"]
    def put(i, a, b, n): (p, _), (r, _) = text(a), text(b); k = alloc(16); mu.mem_write(k, struct.pack("<6H", *map(icons.index, names))); return call(E["t_panel"], i, p, r, k, n) & 0xffffffff
    def click(e): call(q(e[8] + 0x28), e[7] + 16, 0, 0, 0); return call(E["t_clicked"]) & 0xffffffff
    assert show() == []; a = put(0, "But en or \u00e9", "Someone", 3); assert a >> 31 == 1; (x,) = show(); print("  ", *said(), *[b[2:7] for b in x])
    assert said() == [(17, "But en or \u00e9"), (15, "Someone")] and len(cuts) == 2 and [b[3:7] for b in x] == [(n, 1, 1, 8 if i else 3) for i, n in enumerate(names[:3])] and [click(b) for b in x] == [a + 1, a + 2, a + 3]
    c = call(E["t_account_add"], *text("other"), 0, 0) & 0xffffffff; assert c > a + 5; call(E["t_account_remove"], c)
    assert put(a, "Next", "", 1) == a; (y,) = show(); assert said() == [(17, "Next")] and len(y) == 1 and y[0][1] != x[0][1] and click(y[0]) == a + 1 and click(x[2]) == a + 3
    assert put(a, "x", "", 6) == 0 and put(a + 1, "x", "", 0) == 0; b, d = put(0, "Two", "2", 5), put(0, "Three", "", 0); assert b and d and put(0, "Four", "", 0) == 0
    lines = show(); assert [len(l) for l in lines] == [1, 5, 0] and [t for _, t in said()] == ["Next", "Two", "2", "Three"] and [click(k) for k in lines[1]] == [b + i for i in range(1, 6)]
    for i in (a, b, d): call(E["t_panel"], i, 0, 0, 0, -1)
    assert show() == []; del handlers[B + O["text_cut"]], handlers[B + O["page_child"]]; print("above the microphone: place, texts, buttons, click, 3 panels at most, removal: OK")
if O["panel_call"]: panel_test()
else: print("no lines above the microphone for this version")

# ---- long messages. The end of Discord's own "Enter" runs, from the place where the text is too long; what it does before is
# replaced by a few instructions that go to that same place when the text we have put in the box is too long.
def split_test():
    pane, frame, ctx, app, state, window = alloc(O["split_editor"] + 16), STACK + 0x100000, alloc(0x20), alloc(0x40), alloc(0x100), 0x1234
    w(pane, 1); w(pane + 8, 77); w(pane + O["split_editor"], 9 | 3 << 32); w(ctx, app); w(frame + O["split_window"], window); refusal = alloc(24)
    submit, check, code, size = B + O["split_submit"], TRAP + 0x40, B + O["split_call"] - 46, lambda s: len(s.encode("utf-16-le")) // 2
    sent, seen, accept, longer, closures = [], [], [True], [size], []; limit = 2000
    def box(s=None):
        p = state + O["split_text"]
        if s is None: return string(q(p), q(p + 8))
        a, n = text(s); w(p, a); w(p + 8, n)
    def read(): assert R(ARG[0]) == app + 0x28 and R(ARG[1]) == 9 and R(ARG[2]) == 3; return state
    def update():
        sp = R(UC_X86_REG_RSP); c = q(sp + 0x28); s = q(c)
        assert (R(ARG[0]), R(ARG[1]), q(sp + 0x30)) == (app, pane + O["split_editor"], B + O["split_change"]) and string(R(ARG[2]), R(ARG[3])).endswith("::RichTextState")
        assert q(s) == 0 and q(c + 8) == R(ARG[1]) and not mu.mem_read(q(c + 16), 1)[0]; box(string(q(s + 8), q(s + 16))); closures.append(1); return 0
    def enter():  # what Discord decides: too long, sent, or kept in the box
        assert R(ARG[0]) == pane and R(ARG[1]) & 255 == 0 and R(ARG[2]) == window and R(ARG[3]) == ctx and R(UC_X86_REG_RSP) & 15 == 8
    def decide():
        s = box()
        if longer[0](s) > limit: seen.append(size(s)); return 1
        if accept[0]: sent.append(s); box("")
        return 0
    imm = lambda op, v: bytes.fromhex(op) + struct.pack("<Q", v)
    # push rbp, rbx, r15 ; sub rsp, 0x20 ; rbp, rbx, r15, rcx as Discord has them ; call check ; if too long: go through the real code
    body = imm("48 bd", frame) + imm("48 bb", ctx) + imm("49 bf", pane) + imm("48 b8", check) + b"\xff\xd0\x84\xc0"
    jump = imm("48 b9", refusal) + imm("48 b8", code) + b"\xff\xe0"
    done = b"\x48\x83\xc4\x20\x41\x5f\x5b\x5d\xc3"
    saved = bytes(mu.mem_read(submit, 0x80)); native = b"\x55\x53\x41\x57\x48\x83\xec\x20" + body + b"\x74" + bytes([len(jump)]) + jump; assert len(native + done) < 0x80
    after = B + O["split_call"] + 5; windows = []
    handlers[check] = decide; handlers[submit] = enter; handlers[B + O["split_read"]] = read; handlers[B + O["split_update"]] = update
    handlers[B + O["split_refuse"]] = lambda: windows.append((R(ARG[0]), q(R(ARG[1])), q(R(ARG[1]) + 8), R(ARG[2]))) or 0
    def leave():  # the end of the real code. A nested call: back to our few instructions
        mu.reg_write(UC_X86_REG_RIP, submit + len(native) if R(UC_X86_REG_RSP) != top else out)
    handlers[after] = leave; top, out = STACK + 0x180000, TRAP + 0x60
    def press(s):
        sent.clear(); seen.clear(); windows.clear(); box(s); w(refusal, size(s)); w(refusal + 8, limit)
        for r, v in ((UC_X86_REG_RSP, top), (UC_X86_REG_RBP, frame), (UC_X86_REG_RBX, ctx), (UC_X86_REG_R15, pane), (UC_X86_REG_RCX, refusal)): mu.reg_write(r, v)
        mu.mem_write(submit, native + done); mu.ctl_flush_tb(); mu.emu_start(code, out, count=80000000); mu.mem_write(submit, saved)
        assert R(UC_X86_REG_RIP) == out and R(UC_X86_REG_RSP) == top and R(UC_X86_REG_RBP) == frame
        return [size(x) for x in sent]
    words = lambda n: " ".join("salmon%d" % i for i in range(n))
    whole = words(1200); assert press(whole) == [] and windows == [(pane, size(whole), 2000, ctx)] and box() == whole and not closures  # no mod: Discord's window
    call(E["t_split"], 5); r = press(words(600)); assert len(r) == 3 and max(r) <= 2000 and " ".join(sent) == words(600) and box() == "" and not windows
    # more than five: the rest stays in the box, then one message for each press
    long, all_ = words(2500), []; r = press(long); assert len(r) == 5 and not windows; all_ += sent; left = box(); assert left and " ".join(all_ + [left]) == long
    while size(left) > limit: assert len(press(left)) == 1 and not windows; all_ += sent; left = box()
    assert left and " ".join(all_ + [left]) == long and len(all_) > 7; assert len(press(words(600))) == 3  # another text: as before
    call(E["t_split"], 2); assert len(press(words(1200))) == 2 and box(); call(E["t_split"], 5)
    # mentions that are longer once sent: shorter pieces. Far too long whatever we do: Discord's window, and the text is still there
    longer[0] = lambda s: size(s) + 700; assert len(press(words(400))) == 4 and len(seen) == 2 and " ".join(sent) == words(400) and box() == ""
    longer[0] = lambda s: 9999; assert press(words(600)) == [] and len(windows) == 1 and box() == words(600); longer[0] = size
    # Discord keeps the text, as in slow mode: nothing is lost, and nothing more is said
    accept[0] = False; assert press(words(600)) == [] and not windows and box() == words(600); accept[0] = True
    assert press("/nick " + words(600)) == [] and len(windows) == 1 and box() == "/nick " + words(600)
    for start in ("// ", "/* ", "/usr/bin ", "/\n"):  # code and paths are not commands
        r = press(start + words(600)); assert len(r) == 3 and not windows and " ".join(sent) == start + words(600) and box() == "", (start, r)
    for start in ("/nick\n", "/\u00e9quipe ", " /nick ", "s/a/b ", "+:fish: "): assert press(start + words(600)) == [] and len(windows) == 1 and box() == start + words(600), start
    w(refusal, 0); call(E["t_split"], 0); assert press(words(600)) == [] and len(windows) == 1 and box() == words(600)
    for f in (check, submit, after) + tuple(B + O["split_" + x] for x in ("read", "update", "refuse")): del handlers[f]
    # a long text that is pasted. Discord's own code counts it, and turns it into a file above 4000 units: not when we split, up to 40000
    def pasted(s):
        p, n = text(s); mu.reg_write(UC_X86_REG_RSP, top); mu.reg_write(ARG[0], p); mu.reg_write(ARG[1], n)
        mu.emu_start(B + O["split_paste"], B + O["split_paste"] + 5, count=80000000); assert R(UC_X86_REG_RSP) == top and R(UC_X86_REG_RIP) == B + O["split_paste"] + 5
        return R(UC_X86_REG_RAX) & 255
    sizes = ("salut", "a" * 4000, "a" * 4001, "\u00e9" * 8000, "\U0001f41f" * 20000, "a" * 40001)
    assert [pasted(x) for x in sizes] == [0, 0, 1, 1, 1, 1]
    call(E["t_split"], 5); assert [pasted(x) for x in sizes] == [0, 0, 0, 0, 0, 1]; call(E["t_split"], 0); assert pasted("a" * 8000) == 1
    # and Discord's own closure takes our text as it is
    f = q(B + O["split_change"] + 24)
    if mu.mem_read(f, 1) == b"\xe9": f = target(f)
    mem = bytes(mu.mem_read(f, 0x100)); i = mem.index(b"\x66\x0f\x74\x05"); kind = f + i + 8 + struct.unpack_from("<i", mem, i + 4)[0]
    calls = [f + k + 5 + struct.unpack_from("<i", mem, k + 1)[0] for k in range(i, 0xc0) if mem[k] == 0xe8 and mem[k + 4] in (0, 0xff, 5, 6, 0xfa, 0xfb, 0xfc)]
    table, closure, s, flag, got = alloc(0x40), alloc(24), alloc(24), alloc(8), []; name = TRAP + 0x50; w(table + 0x18, name)
    p, n = text("été 🐟"); w(s, 0); w(s + 8, p); w(s + 16, n); w(closure, s); w(closure + 8, pane); w(closure + 16, flag)
    handlers[name] = lambda: mu.mem_write(R(ARG[0]), bytes(mu.mem_read(kind, 16))) or R(ARG[0])
    for x in calls: handlers[x] = lambda: got.append((R(ARG[0]), R(ARG[1]))) or (got.append((q(R(ARG[1])), string(q(R(ARG[1]) + 8), q(R(ARG[1]) + 16)))) if R(ARG[0]) == state else None) or R(ARG[0])
    call(f, closure, state, table, ctx); assert len(calls) == 3 and got[2] == (0, "été 🐟") and mu.mem_read(flag, 1) == b"\1", (calls, got)
    for x in calls + [name]: del handlers[x]
    print("long messages: split, five at most, then one by one, mentions, slow mode, commands, off, pasted text: OK")
if O["split_call"]: split_test()
else: print("long messages cannot be split in this version")

# ---- menu of a member. Discord's own code makes the look of a row, grows the list, and says what the roles allow.
def menu_test():
    ID, USER, OWNER, ROWS, SIZE = 81384788765712384, 0x1234567890, 0x77, 0x5550, 0x220
    host, account, said, methods, state, log = 0x4440, alloc(0x100), alloc(0x1d0), alloc(64), alloc(0x10000), []; loc = B + O["page_loc"]
    methods_trap = TRAP + 0x9000 + 16 * len(handlers); handlers[methods_trap] = lambda: account if R(ARG[0]) == host else 1 / 0; w(methods + 32, methods_trap)
    def lock(): assert [R(ARG[1]), R(ARG[2])] == [account + O["act_client"], loc]; w(R(ARG[0]), state); log.append("lock"); return R(ARG[0])
    handlers[B + O["act_lock"]] = lock; handlers[B + O["act_unlock"]] = lambda: log.append("unlock" if q(R(ARG[0])) == state else "wrong guard") or 0
    def native():  # one row, in a list that is full
        out, sp = R(ARG[0]), R(UC_X86_REG_RSP); assert [R(ARG[1]), R(ARG[2]), R(ARG[3]), q(sp + 0x28), q(sp + 0x30)] == [ROWS, 3, said, host, methods]
        row = alloc(SIZE); w(row, 4); w(out, 1); w(out + 8, row); w(out + 16, 1); log.append("native"); return out
    handlers[B + O["menu_rows"]] = native
    # the function of Discord that computes the permissions, and the hash of an id in its table of the roles
    image = bytes(mu.mem_read(B, pe.OPTIONAL_HEADER.SizeOfImage)); follow = lambda a: a + 5 + struct.unpack_from("<i", image, a + 1)[0]
    (at,) = [m.start() for m in re.finditer(rb"\x49\x8d\x8c\x24..\xff\xff\x4c\x8d\x6d.\x4c\x89\xea\xe8....\x48\x83\xf8\x01", image, re.S)]
    may = follow(image.index(b"\x48\x8d\x4d\xd0\xe8", at, at + 0xa0) + 4); hashed = follow(image.index(b"\x48\x89\xf2\xe8", may, may + 0x100) + 3)
    ROLES = {ID: ("@everyone", 1 << 10 | 1 << 11, 0), 50: ("Mod", 1 << 1 | 1 << 11 | 1 << 2, 7), 51: ("\u00c9quipe", 1 << 14, 3), 52: ("Other", 1 << 40, 9), 53: ("Boss", 1 << 3, 8), 54: ("Nothing", 0, 3), 55: ("Slow", 1 << 52, 1)}
    places, size = 16, O["role_size"]; roles = alloc(0x60); groups = alloc(places * (size + 1) + 16) + places * size; used = [0xff] * places; k = alloc(8)
    for i in range(4): w(roles + 0x30 + 8 * i, 0x1111 * (i + 1))
    for x, (name, bits, position) in ROLES.items():
        w(k, x); h = call(B + hashed, roles + 0x30, k); p = h % places
        while used[p] != 0xff: p = (p + 1) % places
        used[p] = h >> 57; e = groups - (p + 1) * size; b = name.encode(); t = alloc(len(b) + 16); mu.mem_write(t + 16, b)
        w(e, x); w(e + O["role_name"], t); w(e + O["role_name"] + 8, len(b)); w(e + O["role_perms"], bits); mu.mem_write(e + O["role_pos"], struct.pack("<i", position))
    mu.mem_write(groups, bytes(used + used)); w(roles + 0x10, groups); w(roles + 0x18, places - 1); w(roles + 0x28, len(ROLES))
    n = O["read_entry"]; table = alloc(4 * n + 20) + 4 * n; mu.mem_write(table, b"\xff\x22\x80\x33" * 5); entry = table - 2 * n; w(table - 4 * n, 99); w(entry, ID)
    for i, x in enumerate((table, 3, 1, 2)): w(state + 0x10 + O["read_map"] + 8 * i, x)
    people, held = alloc(3 * O["person_size"]), alloc(64); w(entry + O["srv_owner"], OWNER); w(entry + O["srv_roles"], roles); w(entry + O["srv_people"], people); w(entry + O["srv_people"] + 8, 3)
    for i, x in enumerate((3, 4, USER)): w(people + i * O["person_size"] + O["person_id"], x)
    def have(*ids):
        me = people + 2 * O["person_size"] + O["person_roles"]; w(me, held); w(me + 8, len(ids))
        for i, x in enumerate(ids): w(held + 8 * i, x)
        # { 1, owner, roles, ids, how many, server, user }
        ask = alloc(56); [w(ask + 8 * i, x) for i, x in enumerate((1, OWNER, roles + 0x10, held, len(ids), ID, USER))]; return call(B + may, ask)
    leaves = []
    def rows(out):
        cap, data, count = q(out), q(out + 8), q(out + 16); assert count <= cap; found = []
        for i in range(count):
            r = data + i * SIZE; kind = q(r)
            if kind == 4: found.append("--"); continue
            assert kind in (0, 2); look = r + (0x30 if kind == 0 else 0x20); rc, t = (q(r + 8), q(r + 16)) if kind == 0 else (q(r + 16), q(r + 24))
            if kind == 0: assert q(r + 24) == 2
            else: assert q(r + 8) == 0 and mu.mem_read(r + 0x178, 1) == b"\xff"  # Discord does not show the others
            assert mu.mem_read(look + 0x90, 1) == b"\x18" and mu.mem_read(look + 0xa8, 1) == b"\xff" and q(rc) == q(rc + 8) == 1 << 40 and [q(t), q(t + 8), q(t + 16)] == [0, 8, 8]
            name = string(q(look + 0x98), q(look + 0xa0)); f = q(t + 40); assert q(t + 24) == q(t + 32) == f
            if kind == 0: found.append((name, lambda f=f, rc=rc: (lambda o: (call(f, o, rc + 16), rows(o))[1])(alloc(24))))
            else: call(f, rc + 16, 0, 0, 0); found.append(name); leaves.append(r)
        return found
    def menu(user=USER, guild=ID, kind=1):
        log.clear(); w(said, kind); w(said + 8, guild); w(said + O["menu_user"], user); out = alloc(24)
        sp = STACK + 0x180000; w(sp + 0x20, host); w(sp + 0x28, methods); mu.reg_write(UC_X86_REG_RSP, sp)
        for r, v in zip(ARG, (out, ROWS, 3, said)): mu.reg_write(r, v)
        mu.emu_start(B + O["menu_call"], B + O["menu_call"] + 5, count=2000000); assert R(UC_X86_REG_RIP) == B + O["menu_call"] + 5 and R(UC_X86_REG_RSP) == sp
        found = rows(out)
        if len(found) == 1: assert found == ["--"]; return None
        assert log == ["native", "lock", "unlock"] and found[:2] == ["--", "--"] and len(found) == 3 and found[2][0] == "Permissions"; return found[2][1]()
    flat = lambda l: [x if isinstance(x, str) else x[0] for x in l]; inside = lambda l, name: next(x[1]() for x in l if not isinstance(x, str) and x[0] == name)
    def channels():  # the end of Discord's function, with its own frame: the call, then the lines it removes
        app, frame = alloc(32), STACK + 0x100000; w(app, 0xabc0); mu.mem_write(app + 8, struct.pack("<II", 7, 9)); core = state + 0x10; CHAN, CATEGORY, THREAD, DIRECT, EMPTY, LOST = 1000, 1001, 1002, 1003, 1004, 1005
        def session(): assert [R(ARG[0]) & 0xffffffff, R(ARG[1]) & 0xffffffff, R(ARG[2])] == [7, 9, 0xabc0]; return account if signed[0] else 0
        signed = [1]; handlers[B + O["act_session"]] = session
        def shared_text(at, s): b = s.encode(); p = alloc(len(b) + 16); mu.mem_write(p + 16, b); w(at, p); w(at + 8, len(b))
        chans = {}
        for x, kind, parent, rules in ((CHAN, 0, CATEGORY, [(ID, 0, 1 << 11 | 1 << 40, 0), (4242, 1 << 14, 0, 1), (55, 0, 0, 0), (50, 1 << 11, 1 << 14, 0), (USER, 1 << 40, 0, 1), (52, 1 << 2, 1 << 1, 0)]), (CATEGORY, 4, 0, [(51, 1 << 11, 0, 0)]),
                                       (THREAD, 11, CATEGORY, None), (DIRECT, 1, 0, None), (EMPTY, 2, CATEGORY, []), (LOST, 11, 4343, None)):
            c = chans[x] = alloc(0xc0); w(c + O["chan_guild"], kind != 1); w(c + O["chan_guild"] + 8, ID); w(c + O["chan_parent"], parent > 0); w(c + O["chan_parent"] + 8, parent); mu.mem_write(c + O["chan_type"], struct.pack("<H", kind))
            if rules is None: continue
            l, r = alloc(0x28), alloc(0x20 * len(rules) + 8); w(c + O["chan_rules"], l); w(l + 0x18, r); w(l + 0x20, len(rules))
            for i, y in enumerate(rules): mu.mem_write(r + i * 0x20, struct.pack("<QQQQ", *y[:3], y[3] | 0xabab00))
        user = alloc(0x90); shared_text(user + 0x18, "saumon_42")
        def get(at, all): return lambda: (all.get(q(R(ARG[1])), 0) if R(ARG[0]) == core + at else 1 / 0)
        handlers[B + O["chan_get"]] = get(O["chan_map"], chans); handlers[B + O["user_get"]] = get(O["user_map"], {USER: user})
        def room(id, count=1):
            log.clear(); w(frame + O["room_id"], id); w(frame + O["room_app"], app); out, mine = alloc(24), alloc(24); row = alloc(max(count, 1) * SIZE)
            for i in range(count): mu.mem_write(row + i * SIZE, bytes(mu.mem_read(leaf, SIZE)))
            w(mine, count); w(mine + 8, row if count else 8); w(mine + 16, count); sp = STACK + 0x80000; mu.reg_write(UC_X86_REG_RSP, sp); mu.reg_write(UC_X86_REG_RBP, frame)
            mu.reg_write(ARG[0], out); mu.reg_write(ARG[1], mine); mu.emu_start(B + O["room_call"], B + O["room_call"] + 5, count=4000000)
            assert R(UC_X86_REG_RIP) == B + O["room_call"] + 5 and R(UC_X86_REG_RSP) == sp and R(UC_X86_REG_RBP) == frame
            found = rows(out)
            if len(found) == count: return None
            assert log == ["lock", "unlock"] and found[:-1] == ["Send"] * count + ["--"] and found[-1][0] == "Permissions", (log, flat(found)); return found[-1][1]()
        leaf = leaves[0]  # a row made earlier: "Send"
        r = room(CHAN); assert flat(r) == ["Other", "Mod", "@everyone", "Unknown", "saumon_42"], flat(r)
        assert [x[1]() for x in r] == [["+ Ban", "- Kick"], ["+ Send", "- Embed"], ["- Send"], ["+ Embed"], ["None"]]
        assert [flat(room(x)) for x in (CATEGORY, THREAD, EMPTY)] == [["\u00c9quipe"], ["\u00c9quipe"], ["Same"]] and room(CHAN, 5)
        assert room(DIRECT) is None and room(LOST) is None and room(77) is None and log == ["lock", "unlock"] and room(CHAN, 0) is None and log == []
        signed[0] = 0; assert room(CHAN) is None and log == []; signed[0] = 1; call(E["t_permissions"], 0); assert room(CHAN) is None and log == []; call(E["t_permissions"], 1)
        print("menu of a channel: roles in order, members, allowed, denied, category, thread, private messages, signed out, removal: OK")
    names = {1: "Kick", 2: "Ban", 11: "Send", 14: "Embed", 52: "Slow"}; allowed = lambda bits: [v for i, v in names.items() if bits >> i & 1]
    have(50); assert menu() is None and log == ["native"]; call(E["t_permissions"], 1)
    for ids in ((), (50,), (51, 50), (55, 54, 51), (50, 51, 52, 55), (50, 9999)):  # the same answer as Discord. 9999 was deleted
        bits = have(*ids); top = menu(); shown = [x for g in top if not isinstance(g, str) and g[0] != "Roles" for x in g[1]()]
        assert shown == allowed(bits) and flat(top)[-2:] == ["--", "Roles"], (ids, hex(bits), flat(top), shown)
        assert flat(inside(top, "Roles")) == [ROLES[x][0] for x in sorted((x for x in ids if x in ROLES), key=lambda x: (-ROLES[x][2], x))] + ["@everyone"]
    have(55, 54, 51, 50); top = menu(); assert flat(top) == ["Moderation (2)", "Text (3)", "--", "Roles"]; r = inside(top, "Roles")
    assert flat(r) == ["Mod", "\u00c9quipe", "Nothing", "Slow", "@everyone"] and [flat(inside(r, x)) for x in flat(r)] == [["Kick", "Ban", "Send"], ["Embed"], ["None"], ["Slow"], ["Send"]]
    assert have(53, 50) == 0x3f7fffffffffff; top = menu(); assert flat(top) == ["Admin!", "--", "Roles"] and flat(inside(inside(top, "Roles"), "Boss")) == ["Admin!"]
    w(entry + O["srv_owner"], USER); assert flat(menu()) == ["Owner!", "--", "Roles"]; w(entry + O["srv_owner"], OWNER)
    assert flat(menu(OWNER)) == ["Owner!"] and flat(menu(999)) == ["Unknown"] and flat(menu(guild=99)) == ["Unknown"] and flat(menu(guild=12345)) == ["Unknown"]
    assert menu(kind=0) is None and log == ["native"] and menu(guild=0) is None  # private messages
    w(roles + 0x28, 0); assert flat(menu()) == ["Unknown"]; w(roles + 0x28, len(ROLES))
    if O["room_call"]: channels()
    call(E["t_permissions"], 0); assert menu() is None; print("menu of a member: same permissions as Discord, order of the roles, owner, administrator, not loaded, removal: OK")
if O["menu_call"]: menu_test()
else: print("nothing in the menu of a member for this version")
