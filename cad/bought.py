"""Bought parts as simple stand-ins from datasheet dimensions (docs/sources.md). Values marked ASSUMED in params.py.

Local frames are given per function; assembly.py places them.
"""
import cadquery as cq
from params import *
from geom import box, zcyl, xcyl, ycyl, hex_y


# ------------------------------------------------------------------------------------------------ arcade button
def button_static():
    """30 mm snap-in arcade button without its plunger cap. Axis z, panel seat (flange underside) at z = 0.
    Flange ring above the panel (S33: 34.5), housing 29.8 below to BTN_BODY_DEPTH, switch block + terminals to
    BTN_DEPTH (S33: 33.2). The housing has a recess at the top so the cap can travel."""
    fl = zcyl(0, 0, 0, BTN_FLANGE_H, BTN_FLANGE_D).cut(zcyl(0, 0, -1, BTN_FLANGE_H + 1, BTN_CAP_D + 0.4))
    body = zcyl(0, 0, -BTN_BODY_DEPTH, 0.01, BTN_BODY_D).cut(zcyl(0, 0, -BTN_TRAVEL - 0.5, 1, BTN_CAP_D + 0.4))
    sw = box(-BTN_SW_W / 2, BTN_SW_W / 2, -BTN_SW_W / 2, BTN_SW_W / 2, -BTN_DEPTH, -BTN_BODY_DEPTH + 0.01)
    return fl.union(body).union(sw)


def button_cap(press=0.0):
    """Plunger cap, top at BTN_ABOVE - press."""
    return zcyl(0, 0, BTN_FLANGE_H - press, BTN_ABOVE - press, BTN_CAP_D)


def clip_keepout():
    """Volume the snap clips need under the panel (lip underside down BTN_CLIP_DEPTH)."""
    return zcyl(0, 0, -LIP_T - BTN_CLIP_DEPTH, -LIP_T, 2 * BTN_CLIP_R).cut(zcyl(0, 0, -50, 5, BTN_BODY_D))


def terminal_keepout():
    x, y, z = QD_KEEP
    return box(-x / 2, x / 2, -y / 2, y / 2, -BTN_DEPTH - z, -BTN_DEPTH)


# ------------------------------------------------------------------------------------------------ pixel
def pixel():
    """WS2812B on a round 10 mm board (S36, ASSUMED 1.6 mm board + 5050 LED). Board bottom at z = 0, LED up."""
    pcb = zcyl(0, 0, 0, PIXEL_PCB_T, PIXEL_D)
    led = box(-PIXEL_LED[0] / 2, PIXEL_LED[0] / 2, -PIXEL_LED[1] / 2, PIXEL_LED[1] / 2, PIXEL_PCB_T - 0.01, PIXEL_T)
    return pcb.union(led)


# ------------------------------------------------------------------------------------------------ fasteners
def m3_shcs(length):
    """ISO 4762 M3, under-head face at z = 0, head up, shank down."""
    return zcyl(0, 0, 0, M3_HEAD_H, M3_HEAD_D).union(zcyl(0, 0, -length, 0.01, 3.0))


def m3_nut():
    """ISO 4032 M3 nut, axis z, z 0..m."""
    h = cq.Workplane("XY").polygon(6, M3_NUT_AF / 0.8660254).extrude(M3_NUT_M)
    return h.cut(zcyl(0, 0, -1, M3_NUT_M + 1, 3.0))


def insert_m3():
    """Heat-set insert stand-in, axis z, top at z = 0, going down."""
    return zcyl(0, 0, -INSERT_L, 0, INSERT_OD).cut(zcyl(0, 0, -INSERT_L - 1, 1, 3.0))


def m2_self_tapper(length):
    """Pan-head M2 self-tapping screw, axis +z, under-head face at z = 0, shank towards -z."""
    return zcyl(0, 0, 0, M2_HEAD_H, M2_HEAD_D).union(zcyl(0, 0, -length, 0.01, M2_SCREW_D))


def foot():
    return zcyl(0, 0, -FOOT_H, 0, FOOT_D)


# ------------------------------------------------------------------------------------------------ electronics
def esp32():
    """ESP32-S3-DevKitC-1 v1.1 stand-in: PCB, module (ASSUMED 18 x 25.5 x 3.1 at the antenna end), header plastic
    and pins up, pin tails below, two USB-C receptacles (ASSUMED 9 x 7.4 x 3.2) at the USB end. Local: PCB bottom
    at z = 0, USB end at x = 0, antenna end at x = ESP_L."""
    w = ESP_W / 2
    s = box(0, ESP_L, -w, w, 0, ESP_PCB_T)
    s = s.union(box(ESP_L - 18.5, ESP_L - 0.5, -12.75, 12.75, ESP_PCB_T, ESP_PCB_T + 3.1))
    for sy in (1, -1):
        yc = sy * (w - ESP_PIN_IN)
        x0 = 8.0 - 1.27
        x1 = 8.0 + 21 * 2.54 + 1.27
        s = s.union(box(x0, x1, yc - 1.27, yc + 1.27, ESP_PCB_T, ESP_PCB_T + 2.5))
        s = s.union(box(x0, x1, yc - 0.32, yc + 0.32, ESP_PCB_T + 2.5, ESP_PCB_T + 8.5))
        s = s.union(box(x0, x1, yc - 0.32, yc + 0.32, -ESP_TAIL, 0.01))
    for yc in (-6.0, 6.0):
        s = s.union(box(-1.0, 7.4, yc - 4.5, yc + 4.5, ESP_PCB_T, ESP_PCB_T + 3.2))
    return s


def dupont_keepout():
    """Dupont housings on both header rows (local frame of esp32())."""
    w = ESP_W / 2
    out = None
    for sy in (1, -1):
        yc = sy * (w - ESP_PIN_IN)
        b = box(8.0 - 1.4, 8.0 + 21 * 2.54 + 1.4, yc - 1.4, yc + 1.4, ESP_PCB_T + 2.5, ESP_PCB_T + 8.5 + DUPONT_H)
        out = b if out is None else out.union(b)
    return out


def perfboard():
    """2 x 8 cm prototype board (ASSUMED), local: corner at (0, 0), bottom at z = 0, holes at hole_in."""
    p = PERF
    s = box(0, p["w"], 0, p["l"], 0, p["t"])
    for x in (p["hole_in"], p["w"] - p["hole_in"]):
        for y in (p["hole_in"], p["l"] - p["hole_in"]):
            s = s.cut(zcyl(x, y, -1, p["t"] + 1, p["hole_d"]))
    return s


def lever():
    return box(0, LEVER[0], 0, LEVER[1], 0, LEVER[2])


def capacitor():
    return zcyl(0, 0, 0, CAP["h"], CAP["d"])


def buzzer():
    b = BUZZ
    return box(0, b["w"], 0, b["l"], 0, b["t"]).union(zcyl(b["w"] / 2, b["l"] / 2, b["t"] - 0.01, b["t"] + b["h"], b["d"]))


def dc_jack():
    """Panel DC jack (ASSUMED DC-099 style), axis along +x into the box. Local origin = panel outer face centre."""
    j = DCJACK
    flange = xcyl(0, 0, -2.0, 0.0, j["flange_d"])
    body = xcyl(0, 0, -0.01, j["body_l"], j["body_d"])
    nut = cq.Workplane("YZ").polygon(6, j["nut_af"] / 0.8660254).extrude(2.5).translate((WALL, 0, 0))
    return flange.union(body).union(nut)


def rocker():
    """KCD11 mini rocker (bezel 10.5 x 15 x 2 ASSUMED, body 8.8 x 13.6 x 14 deep ASSUMED). Local origin = panel outer
    face centre, body towards +x, long side along z."""
    bezel = box(-2.0, 0, -5.25, 5.25, -7.5, 7.5)
    body = box(0, 14.0, -4.4, 4.4, -6.8, 6.8)
    return bezel.union(body)


def menu_button():
    """12 mm momentary panel button (ASSUMED): cap outside, threaded body inside, nut on the inner face. Axis +y into
    the box, local origin = panel outer face centre."""
    m = MENU
    cap = ycyl(0, 0, -3.0, 0.0, m["cap_d"])
    body = ycyl(0, 0, -0.01, m["body_l"], m["body_d"])
    nut = ycyl(0, 0, WALL, WALL + 2.0, m["nut_d"])
    return cap.union(body).union(nut)


def tm1637():
    """TM1637 4-digit 0.36 in module (ASSUMED): display body in front (towards -y), PCB behind it, 4 holes.
    Local origin = display face centre, the module extends towards +y."""
    pw, ph, pt = DISP["pcb"]
    fw, fh, fd = DISP["face"]
    face = box(-fw / 2, fw / 2, 0, fd, -fh / 2, fh / 2)
    pcb = box(-pw / 2, pw / 2, fd, fd + pt, -ph / 2, ph / 2)
    dx, dz = pw / 2 - DISP["hole_in"], ph / 2 - DISP["hole_in"]
    for sx in (-1, 1):
        for sz in (-1, 1):
            pcb = pcb.cut(ycyl(sx * dx, sz * dz, fd - 1, fd + pt + 1, DISP["hole_d"]))
    return face.union(pcb)
