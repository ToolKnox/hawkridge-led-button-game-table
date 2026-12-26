"""Printed parts of the LED button game table, built in the assembly frame of the canonical quadrant Q0
(front-left, x < 0, y < 0). Other modules are Q0 turned about z (assembly.py).

halo()            translucent ring around one button, built at the origin (button axis = z axis)
tile()            top tile of one module (2 x 2 buttons), Q0 position
tray(power)       open-top tray of one module, Q0 position; power=True adds the electronics features (power tray)
Helpers give the positions shared with assembly.py and the checks.
"""
import math
import cadquery as cq
from params import *
from geom import box, zcyl, ycyl, x_teardrop, y_teardrop

LO = -MOD + MOD_GAP          # -147.9  outer faces of the Q0 outline
HI = -MOD_GAP                # -0.1
IN_LO = LO + WALL            # -145.9  inner faces of the walls
IN_HI = HI - WALL            # -2.1


def button_centres():
    """Button axes of Q0: (x, y), grid cells (r, c) with r, c in 0..1."""
    return [(-MOD + PITCH / 2 + c * PITCH, -MOD + PITCH / 2 + r * PITCH) for r in (0, 1) for c in (0, 1)]


def pixel_xy(cx, cy):
    a = math.radians(PIXEL_ANGLE)
    return cx + PIXEL_R * math.cos(a), cy + PIXEL_R * math.sin(a)


def screw_axes():
    """Tile screw axes (corner bosses) of Q0."""
    vals = (LO + SCREW_IN, HI - SCREW_IN)
    return [(x, y) for x in vals for y in vals]


def esp_x0():
    """x of the PCB's USB end (the PCB runs from here towards +x)."""
    return IN_LO + ESP_USB_GAP


def perf_holes():
    p = PERF
    xs = (p["x0"] + p["hole_in"], p["x0"] + p["w"] - p["hole_in"])
    ys = (p["y0"] + p["hole_in"], p["y0"] + p["l"] - p["hole_in"])
    return [(x, y) for x in xs for y in ys]


def disp_holes():
    """TM1637 PCB hole centres (x, z) on the front wall."""
    pw, ph, _ = DISP["pcb"]
    dx, dz = pw / 2 - DISP["hole_in"], ph / 2 - DISP["hole_in"]
    return [(DISP["xc"] + sx * dx, DISP["zc"] + sz * dz) for sx in (-1, 1) for sz in (-1, 1)]


def disp_y():
    """y of the display face (outer wall face), of the PCB front and of the PCB back."""
    face = LO
    pcb_front = LO + DISP["face"][2]
    return face, pcb_front, pcb_front + DISP["pcb"][2]


# ------------------------------------------------------------------------------------------------ halo
def cone(z_top, z_bot, d_top, d_bot):
    """Solid cone frustum along z from diameter d_top at z_top to d_bot at z_bot."""
    h = z_top - z_bot
    s = cq.Solid.makeCone(d_bot / 2, d_top / 2, h, cq.Vector(0, 0, z_bot), cq.Vector(0, 0, 1))
    return cq.Workplane("XY").add(s)


def halo():
    c0, c1 = CONE_Z
    outer = zcyl(0, 0, c0, 0, HALO_OD).union(cone(c0, c1, HALO_OD, HALO_BODY_OD)).union(
        zcyl(0, 0, -HALO_H, c1 + 0.01, HALO_BODY_OD))
    s = outer.cut(zcyl(0, 0, -HALO_H - 1, 1, BTN_HOLE_D))                     # button hole through the lip
    s = s.cut(zcyl(0, 0, -HALO_H - 1, -LIP_T, HALO_BODY_ID))                 # room for the snap clips under the lip
    a = math.radians(PIXEL_ANGLE)
    px, py = PIXEL_R * math.cos(a), PIXEL_R * math.sin(a)
    w, d = LED_RECESS
    rec = box(-w / 2, w / 2, -w / 2, w / 2, -HALO_H - 1, -HALO_H + d).rotate((0, 0, 0), (0, 0, 1), PIXEL_ANGLE)
    return s.cut(rec.translate((px, py, 0)))


# ------------------------------------------------------------------------------------------------ tile
def tile():
    s = box(LO, HI, LO, HI, -TILE_T, 0)
    rib_lo, rib_hi = IN_LO + LOOSE_CLR, IN_HI - LOOSE_CLR
    v = -MOD / 2                              # one rib each way between the cups
    s = s.union(box(v - RIB_T / 2, v + RIB_T / 2, rib_lo, rib_hi, CUP_BOTTOM, -TILE_T + 0.5))
    s = s.union(box(rib_lo, rib_hi, v - RIB_T / 2, v + RIB_T / 2, CUP_BOTTOM, -TILE_T + 0.5))
    for cx, cy in button_centres():
        s = s.union(zcyl(cx, cy, CUP_BOTTOM, -TILE_T + 0.5, CUP_OD))
    c0, c1 = CONE_Z
    for cx, cy in button_centres():
        s = s.cut(zcyl(cx, cy, c0, 1, TILE_BORE_D))                          # around the halo top band
        s = s.cut(cone(c0, c1, HALO_OD, HALO_BODY_OD).translate((cx, cy, 0)))  # the seat cone (halo contact)
        s = s.cut(zcyl(cx, cy, CUP_BOTTOM - 1, c1 + 0.01, CUP_ID))
    b = (BOSS - 2 * LOOSE_CLR) / 2
    for x, y in screw_axes():
        x += TILE_SCREW_DX
        s = s.union(box(x - b, x + b, y - b, y + b, TRAY_BOSS_TOP, -TILE_T + 0.5))
        s = s.cut(zcyl(x, y, TRAY_BOSS_TOP - 1, 1, M3_CLEAR))
        s = s.cut(zcyl(x, y, -M3_CBORE_H, 1, M3_CBORE_D))
    return s


# ------------------------------------------------------------------------------------------------ tray
def corner_boss(x, y):
    """Square boss at a corner of the tray, top at TRAY_BOSS_TOP, with a gusset that prints without supports."""
    sx = -1 if x < -MOD / 2 else 1          # direction from the axis towards the nearest outer wall
    sy = -1 if y < -MOD / 2 else 1
    cxw = x + sx * (BOSS / 2)               # corner point (wall inner faces)
    cyw = y + sy * (BOSS / 2)
    top = TRAY_BOSS_TOP
    bot = top - TRAY_BOSS_H
    s = box(x - BOSS / 2 - sx * 0.5, x + BOSS / 2 + sx * 0.5, y - BOSS / 2 - sy * 0.5, y + BOSS / 2 + sy * 0.5, bot, top)
    # gusset: loft from the boss footprint (z = bot) to a small square in the corner (z = bot - GUSSET_DROP)
    big = (x, y, BOSS)
    small_c = (cxw - sx * 0.75, cyw - sy * 0.75)
    g = (cq.Workplane("XY").workplane(offset=bot - GUSSET_DROP).center(*small_c).rect(1.5 + 1.0, 1.5 + 1.0)
         .workplane(offset=GUSSET_DROP + 0.01).center(big[0] - small_c[0], big[1] - small_c[1]).rect(BOSS, BOSS)
         .loft(combine=True))
    s = s.union(g)
    s = s.cut(zcyl(x, y, top - M3_INSERT_DEPTH, top + 1, M3_INSERT_HOLE))
    return s


def window_x(x0, x1):
    """Cable window through the north (inner) wall: x0..x1, vertical part WIN_Z, 45 degree roof."""
    w = x1 - x0
    z0, z1 = WIN_Z
    pts = [(x0, z0), (x1, z0), (x1, z1), (x0 + w / 2, z1 + w / 2), (x0, z1)]
    return cq.Workplane("XZ").polyline(pts).close().extrude(-(WALL + 2)).translate((0, IN_HI - 1, 0))


def window_y(y0, y1):
    w = y1 - y0
    z0, z1 = WIN_Z
    pts = [(y0, z0), (y1, z0), (y1, z1), (y0 + w / 2, z1 + w / 2), (y0, z1)]
    return cq.Workplane("YZ").polyline(pts).close().extrude(WALL + 2).translate((IN_HI - 1, 0, 0))


def tray(power=False):
    z0 = -H_TOTAL
    s = box(LO, HI, LO, HI, z0, TRAY_TOP).cut(box(IN_LO, IN_HI, IN_LO, IN_HI, z0 + FLOOR_T, TRAY_TOP + 1))
    for x, y in screw_axes():
        s = s.union(corner_boss(x, y))
    # inner walls: east (x = HI) and north (y = HI); bolts and windows at the same distance u from the centre
    for u in JOIN_U:
        s = s.cut(x_teardrop(-u, JOIN_Z, IN_HI - 1, HI + 1, M3_CLEAR))      # east wall, hole along x

    for u in JOIN_U_N:
        s = s.cut(y_teardrop(-u, JOIN_Z, IN_HI - 1, HI + 1, M3_CLEAR))      # north wall, hole along y
    s = s.cut(window_y(-WIN_U[1], -WIN_U[0]))
    s = s.cut(window_x(-WIN_U[1], -WIN_U[0]))
    if power:
        s = power_features(s)
    return s


def frame(x0, x1, y0, y1):
    """Locating frame on the floor around a footprint (clearance LOOSE_CLR, rails FRAME_T x FRAME_H)."""
    c, t = LOOSE_CLR, FRAME_T
    o = box(x0 - c - t, x1 + c + t, y0 - c - t, y1 + c + t, FLOOR_TOP - 0.5, FLOOR_TOP + FRAME_H)
    return o.cut(box(x0 - c, x1 + c, y0 - c, y1 + c, FLOOR_TOP - 1, FLOOR_TOP + FRAME_H + 1))


def disp_post(x, z):
    """Square post on the front wall's inner face with a 45 degree gusset underneath; M2 pilot along y."""
    p = DISP["post"] / 2
    _, pcb_front, _ = disp_y()
    L = pcb_front - IN_LO
    prof = [(IN_LO - 0.5, z - p - L), (IN_LO - 0.5, z + p), (pcb_front, z + p), (pcb_front, z - p), (IN_LO + 0.01, z - p - L)]
    post = cq.Workplane("YZ").polyline(prof).close().extrude(2 * p).translate((x - p, 0, 0))
    return post


def power_features(s):
    fz = FLOOR_TOP
    # --- ESP32 cradle: centre rib, two side rails, end stop at the antenna end
    x0 = esp_x0()
    x1 = x0 + ESP_L
    yc = ESP_YC
    s = s.union(box(x0 + 3, x1 - 3, yc - ESP_RIB[0] / 2, yc + ESP_RIB[0] / 2, fz - 0.5, fz + ESP_RIB[1]))
    for sy in (-1, 1):
        yi = yc + sy * (ESP_W / 2 + SLIDE_CLR)
        s = s.union(box(x0 + 4, x1 - 4, yi, yi + sy * 1.6, fz - 0.5, fz + ESP_SIDE_H))
    s = s.union(box(x1 + SLIDE_CLR, x1 + SLIDE_CLR + 1.6, yc - ESP_W / 2, yc + ESP_W / 2, fz - 0.5, fz + ESP_RIB[1] + 3.0))
    # USB slot in the west wall
    uz = fz + ESP_RIB[1] + ESP_PCB_T + 1.6
    s = s.cut(box(LO - 1, IN_LO + 1, yc - USB_SLOT[0] / 2, yc + USB_SLOT[0] / 2, uz - USB_SLOT[1] / 2, uz + USB_SLOT[1] / 2))
    # --- perfboard posts
    for x, y in perf_holes():
        s = s.union(zcyl(x, y, fz - 0.5, fz + PERF["post_h"], PERF["post_d"]))
        s = s.cut(zcyl(x, y, fz + PERF["post_h"] - 6.0, fz + PERF["post_h"] + 1, M2_PILOT))
    # --- lever connector frames, capacitor ring, buzzer frame
    for lx, ly in LEVERS:
        s = s.union(frame(lx, lx + LEVER[0], ly, ly + LEVER[1]))
    s = s.union(zcyl(CAP["x"], CAP["y"], fz - 0.5, fz + 4.0, CAP["d"] + 2 * LOOSE_CLR + 2 * FRAME_T)
                .cut(zcyl(CAP["x"], CAP["y"], fz - 1, fz + 5, CAP["d"] + 2 * LOOSE_CLR)))
    b = BUZZ
    s = s.union(frame(b["x0"], b["x0"] + b["w"], b["y0"], b["y0"] + b["l"]))
    # --- west wall: DC jack (teardrop) and rocker cut-out
    s = s.cut(x_teardrop(DCJACK["y"], DCJACK["z"], LO - 1, IN_LO + 1, DCJACK["hole"]))
    r = ROCKER
    s = s.cut(box(LO - 1, IN_LO + 1, r["y"] - r["w"] / 2, r["y"] + r["w"] / 2, r["z"] - r["h"] / 2, r["z"] + r["h"] / 2))
    # --- front wall: display window + posts, menu button hole
    fw, fh, _ = DISP["face"]
    c = DISP["win_clr"]
    s = s.cut(box(DISP["xc"] - fw / 2 - c, DISP["xc"] + fw / 2 + c, LO - 1, IN_LO + 1,
                  DISP["zc"] - fh / 2 - c, DISP["zc"] + fh / 2 + c))
    _, pcb_front, _ = disp_y()
    for x, z in disp_holes():
        s = s.union(disp_post(x, z))
        s = s.cut(ycyl(x, z, LO + 0.7, pcb_front + 1, M2_PILOT))     # plain M2 pilot (prints round at 1.7 mm)
    s = s.cut(y_teardrop(MENU["x"], MENU["z"], LO - 1, IN_LO + 1, MENU["hole"]))
    return s
