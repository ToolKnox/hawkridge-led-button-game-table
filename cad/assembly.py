"""Assembly: printed parts + bought stand-ins + fasteners in the assembly frame.

parts(press)        list of dicts: name, kind (printed|bought|fastener), shape, colour, module
screws()            every screw / axis with its point, direction and the hole it needs on each part
keepouts()          volumes that must stay free (clips, terminals, pixel wires, Dupont housings, board parts)
declared(a, b)      reason when an overlap between parts a and b is intended
cells()             grid cell (r, c) -> button axis (x, y), and the module that holds it
press = how far every button cap is pushed down (0 = rest).
"""
import math
from params import *
import parts as P
import bought as B

PLA_DARK = (0.16, 0.17, 0.19)
PLA_GREY = (0.33, 0.35, 0.38)
HALO_WHITE = (0.93, 0.94, 0.95)
BTN_CLEAR = (0.86, 0.90, 0.95)
STEEL = (0.62, 0.62, 0.66)
GOLD = (0.80, 0.65, 0.25)
PCB = (0.10, 0.35, 0.20)
BLACK = (0.10, 0.10, 0.11)
LEVER_C = (0.85, 0.85, 0.80)
RUBBER = (0.12, 0.12, 0.12)

# module k: angle about z applied to the Q0 geometry
MODULES = {0: 0.0, 3: 90.0, 2: 180.0, 1: 270.0}


def rz(p, deg):
    a = math.radians(deg)
    return (p[0] * math.cos(a) - p[1] * math.sin(a), p[0] * math.sin(a) + p[1] * math.cos(a), p[2])


def rot(shape, deg):
    return shape if deg == 0 else shape.rotate((0, 0, 0), (0, 0, 1), deg)


def cell_of(x, y):
    return int(round((y + MOD - PITCH / 2) / PITCH)), int(round((x + MOD - PITCH / 2) / PITCH))


def cells():
    """{(r, c): dict(xy=(x, y), module=k, pixel=(x, y))} for the whole grid."""
    out = {}
    for k, a in MODULES.items():
        for cx, cy in P.button_centres():
            x, y, _ = rz((cx, cy, 0), a)
            px, py, _ = rz(P.pixel_xy(cx, cy) + (0,), a)
            out[cell_of(x, y)] = dict(xy=(round(x, 6), round(y, 6)), module=k, pixel=(round(px, 6), round(py, 6)))
    return out


def join_bolts():
    """Wall bolts: name, head point (under-head face), direction of the shank, the two trays."""
    out = []
    for i, u in enumerate(JOIN_U):
        out.append((f"bolt_S{i}", (P.IN_HI, -u, JOIN_Z), (1, 0, 0), "tray_Q0", "tray_Q3"))
        out.append((f"bolt_N{i}", (P.IN_HI, u, JOIN_Z), (1, 0, 0), "tray_Q1", "tray_Q2"))
        out.append((f"bolt_W{i}", (-u, P.IN_HI, JOIN_Z), (0, 1, 0), "tray_Q0", "tray_Q1"))
        out.append((f"bolt_E{i}", (u, P.IN_HI, JOIN_Z), (0, 1, 0), "tray_Q3", "tray_Q2"))
    return out


def _along(shape, d):
    """Local +z (head up) / -z (shank) -> shank along d (unit x or y)."""
    if d == (1, 0, 0):
        return shape.rotate((0, 0, 0), (0, 1, 0), -90)
    if d == (0, 1, 0):
        return shape.rotate((0, 0, 0), (1, 0, 0), 90)
    if d == (0, -1, 0):
        return shape.rotate((0, 0, 0), (1, 0, 0), -90)
    raise ValueError(d)


def parts(press=0.0, modules=(0, 1, 2, 3)):
    raw = []

    def add(name, kind, shape, colour, module=None):
        raw.append(dict(name=name, kind=kind, shape=shape, colour=colour, module=module))

    tile = P.tile()
    tray = P.tray(False)
    tray_p = P.tray(True)
    halo = P.halo()
    bst, pix, scr, ins, ft = B.button_static(), B.pixel(), B.m3_shcs(TILE_SCREW_L), B.insert_m3(), B.foot()
    for k in modules:
        a = MODULES[k]
        add(f"tile_Q{k}", "printed", rot(tile, a), PLA_DARK, k)
        add(f"tray_Q{k}", "printed", rot(tray_p if k == 0 else tray, a), PLA_GREY, k)
        for cx, cy in P.button_centres():
            x, y, _ = rz((cx, cy, 0), a)
            r, c = cell_of(x, y)
            add(f"halo_{r}{c}", "printed", rot(halo, a).translate((x, y, 0)), HALO_WHITE, k)
            add(f"btn_{r}{c}", "bought", bst.translate((x, y, 0)), BTN_CLEAR, k)
            add(f"cap_{r}{c}", "bought", B.button_cap(press).translate((x, y, 0)), BTN_CLEAR, k)
            px, py, _ = rz(P.pixel_xy(cx, cy) + (0,), a)
            add(f"pixel_{r}{c}", "bought", rot(pix, PIXEL_ANGLE + a).translate((px, py, -HALO_H - PIXEL_PCB_T)), PCB, k)
        for i, (sx, sy) in enumerate(P.screw_axes()):
            x, y, _ = rz((sx, sy, 0), a)
            add(f"screw_Q{k}_{i}", "fastener", scr.translate((x, y, -M3_CBORE_H)), STEEL, k)
            add(f"insert_Q{k}_{i}", "fastener", ins.translate((x, y, TRAY_BOSS_TOP)), GOLD, k)
            fx, fy, _ = rz((P.LO + 12.0 if sx < -MOD / 2 else P.HI - 12.0, P.LO + 12.0 if sy < -MOD / 2 else P.HI - 12.0, 0), a)
            add(f"foot_Q{k}_{i}", "bought", ft.translate((fx, fy, -H_TOTAL)), RUBBER, k)
    if set(modules) == {0, 1, 2, 3}:
        bolt, nut = B.m3_shcs(JOIN_SCREW_L), B.m3_nut()
        for name, p, d, ta, tb in join_bolts():
            add(name, "fastener", _along(bolt, d).translate(p), STEEL)
            q = tuple(p[i] + d[i] * (2 * WALL + 2 * MOD_GAP) for i in range(3))
            add(name.replace("bolt", "nut"), "fastener", _along(nut.mirror("XY"), d).translate(q), STEEL)
    if 0 in modules:
        fz = FLOOR_TOP
        add("esp32", "bought", B.esp32().translate((P.esp_x0(), ESP_YC, fz + ESP_RIB[1] - ESP_DROP)), PCB, 0)
        pz = fz + PERF["post_h"]
        add("perfboard", "bought", B.perfboard().translate((PERF["x0"], PERF["y0"], pz)), (0.75, 0.55, 0.25), 0)
        for i, (x, y) in enumerate(P.perf_holes()):
            add(f"screw_perf{i}", "fastener", B.m2_self_tapper(6.0).translate((x, y, pz + PERF["t"])), STEEL, 0)
        for nm, (lx, ly) in zip(("lever_5v", "lever_gnd"), LEVERS):
            add(nm, "bought", B.lever().translate((lx, ly, fz)), LEVER_C, 0)
        add("capacitor", "bought", B.capacitor().translate((CAP["x"], CAP["y"], fz)), (0.15, 0.20, 0.45), 0)
        add("buzzer", "bought", B.buzzer().translate((BUZZ["x0"], BUZZ["y0"], fz)), BLACK, 0)
        add("dcjack", "bought", B.dc_jack().translate((P.LO, DCJACK["y"], DCJACK["z"])), BLACK, 0)
        add("rocker", "bought", B.rocker().translate((P.LO, ROCKER["y"], ROCKER["z"])), BLACK, 0)
        add("menu", "bought", B.menu_button().translate((MENU["x"], P.LO, MENU["z"])), (0.85, 0.15, 0.12), 0)
        add("display", "bought", B.tm1637().translate((DISP["xc"], P.LO, DISP["zc"])), (0.15, 0.15, 0.17), 0)
        _, _, pcb_back = P.disp_y()
        for i, (x, z) in enumerate(P.disp_holes()):
            add(f"screw_disp{i}", "fastener", _along(B.m2_self_tapper(6.0), (0, -1, 0)).translate((x, pcb_back, z)), STEEL, 0)
    return raw


def screws():
    out = []

    def add(name, p, d, holes):
        out.append(dict(name=name, p=p, d=d, holes=holes))

    for k, a in MODULES.items():
        for i, (sx, sy) in enumerate(P.screw_axes()):
            x, y, _ = rz((sx, sy, 0), a)
            add(f"tile screw Q{k}.{i} M3x8 ISO 4762", (x, y, 0), (0, 0, 1),
                {f"tile_Q{k}": M3_CLEAR, f"tray_Q{k}": M3_INSERT_HOLE, f"insert_Q{k}_{i}": 3.0, f"screw_Q{k}_{i}": 3.0})
    for rc, v in sorted(cells().items()):
        r, c = rc
        k = v["module"]
        add(f"button axis {r}{c}", v["xy"] + (0,), (0, 0, 1),
            {f"halo_{r}{c}": BTN_HOLE_D, f"tile_Q{k}": TILE_BORE_D, f"btn_{r}{c}": BTN_BODY_D, f"cap_{r}{c}": BTN_CAP_D})
        add(f"pixel axis {r}{c}", v["pixel"] + (0,), (0, 0, 1), {f"pixel_{r}{c}": PIXEL_D})
    for name, p, d, ta, tb in join_bolts():
        add(f"wall {name} M3x10 + nut", p, d, {ta: M3_CLEAR, tb: M3_CLEAR, name: 3.0, name.replace("bolt", "nut"): 3.0})
    for i, (x, y) in enumerate(P.perf_holes()):
        add(f"perfboard screw {i} M2x6", (x, y, 0), (0, 0, 1), {"tray_Q0": M2_PILOT, "perfboard": PERF["hole_d"],
                                                                f"screw_perf{i}": M2_SCREW_D})
    for i, (x, z) in enumerate(P.disp_holes()):
        add(f"display screw {i} M2x6", (x, 0, z), (0, 1, 0), {"tray_Q0": M2_PILOT, "display": DISP["hole_d"],
                                                               f"screw_disp{i}": M2_SCREW_D})
    add("DC jack axis", (0, DCJACK["y"], DCJACK["z"]), (1, 0, 0), {"tray_Q0": DCJACK["hole"], "dcjack": DCJACK["body_d"]})
    add("menu button axis", (MENU["x"], 0, MENU["z"]), (0, 1, 0), {"tray_Q0": MENU["hole"], "menu": MENU["body_d"]})
    return out


def keepouts():
    """name, shape, owners (parts allowed inside)."""
    out = []
    clip, term = B.clip_keepout(), B.terminal_keepout()
    for rc, v in sorted(cells().items()):
        r, c = rc
        x, y = v["xy"]
        out.append((f"clips_{r}{c}", clip.translate((x, y, 0)), {f"btn_{r}{c}"}))
        out.append((f"terminals_{r}{c}", term.translate((x, y, 0)), set()))
        px, py = v["pixel"]
        d, h = PIXEL_WIRE_KEEP
        from geom import zcyl
        z0 = -HALO_H - PIXEL_PCB_T
        out.append((f"pixel_wires_{r}{c}", zcyl(px, py, z0 - h, z0, d), set()))
    from geom import box
    out.append(("dupont", B.dupont_keepout().translate((P.esp_x0(), ESP_YC, FLOOR_TOP + ESP_RIB[1])), {"esp32"}))
    pz = FLOOR_TOP + PERF["post_h"] + PERF["t"]
    out.append(("perfboard_parts", box(PERF["x0"] + 4, PERF["x0"] + PERF["w"] - 4, PERF["y0"] + 4, PERF["y0"] + PERF["l"] - 4,
                                       pz, pz + PERF_KEEP_H), set()))
    _, _, pcb_back = P.disp_y()
    kx, kz, ky = DISP_PIN_KEEP
    x1 = DISP["xc"] + DISP["pcb"][0] / 2
    out.append(("display_pins", box(x1 - kx, x1, pcb_back + 0.01, pcb_back + ky, DISP["zc"] - kz / 2, DISP["zc"] + kz / 2), set()))
    uz = FLOOR_TOP + ESP_RIB[1] + ESP_PCB_T + 1.6
    out.append(("usb_plugs", box(P.LO - 25, P.IN_LO - 0.01, ESP_YC - 11, ESP_YC + 11, uz - 4, uz + 4), set()))
    out.append(("dc_plug", box(P.LO - 25, P.LO - 2.01, DCJACK["y"] - 6, DCJACK["y"] + 6, DCJACK["z"] - 6, DCJACK["z"] + 6), set()))
    return out


SELF_TAP = ("screw_perf", "screw_disp")


def declared(a, b):
    pair = {a, b}
    if any(n.startswith("insert_") for n in pair) and any(n.startswith("tray_") for n in pair):
        ia = [n for n in pair if n.startswith("insert_")][0]
        ta = [n for n in pair if n.startswith("tray_")][0]
        if ia.split("_")[1] == ta.split("_")[1]:
            return "heat-set insert (melt-in)"
    if any(n.startswith(SELF_TAP) for n in pair) and "tray_Q0" in pair:
        return "self-tapping thread in a 1.7 mm pilot"
    return None
