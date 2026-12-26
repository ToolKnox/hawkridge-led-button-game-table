"""Renders (no paid tools): own z-buffer rasteriser on the CadQuery tessellation, flat + Lambert shading
(same rasteriser as the O9 tic-tac-toe-robot, our own code). Lit halo rings are drawn emissive.

Run from cad/:  ../../../.tools/cq-venv/bin/python render.py [job ...]
Writes ../renders/cover.png, exploded.png, detail-*.png (no text overlay).
"""
import math
import os
import sys
import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from params import *  # noqa
import assembly  # noqa
from geom import box  # noqa

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "renders")
W, H, SS = 1600, 1200, 2

# a game in progress: lit halos (r, c) -> colour (render only)
LIT = {(0, 1): (1.0, 0.18, 0.12), (1, 3): (0.15, 0.85, 0.25), (2, 0): (0.15, 0.45, 1.0), (3, 2): (1.0, 0.80, 0.10),
       (1, 1): (0.95, 0.25, 0.85), (2, 2): (0.10, 0.85, 0.95)}
HALO_OFF = (0.80, 0.82, 0.84)


def tess(shape, tol=0.08):
    vs, ts = shape.tessellate(tol, 0.25)
    V = np.array([(v.x, v.y, v.z) for v in vs], dtype=np.float64)
    T = np.array(ts, dtype=np.int64)
    return V, T


def look_at(eye, target, up=(0, 0, 1)):
    eye, target, up = map(lambda a: np.array(a, float), (eye, target, up))
    f = target - eye; f /= np.linalg.norm(f)
    r = np.cross(f, up); r /= np.linalg.norm(r)
    u = np.cross(r, f)
    return eye, r, u, f


def render(meshes, eye, target, fov=30.0, fname="x.png", bg_top=(0.97, 0.97, 0.98), bg_bot=(0.80, 0.82, 0.85),
           light=(-0.4, -0.6, 1.0), up=(0, 0, 1)):
    w, h = W * SS, H * SS
    eye, r, u, f = look_at(eye, target, up)
    L = np.array(light, float); L /= np.linalg.norm(L)
    zbuf = np.full((h, w), np.inf)
    img = np.zeros((h, w, 3))
    t = np.linspace(0, 1, h)[:, None]
    img[:] = (np.array(bg_top) * (1 - t) + np.array(bg_bot) * t)[:, None, :]
    fl = 0.5 * h / math.tan(math.radians(fov) / 2)
    for V, T, col, emissive in meshes:
        rel = V - eye
        xc, yc, zc = rel @ r, rel @ u, rel @ f
        sx = w / 2 + fl * xc / np.where(zc > 1e-6, zc, 1e-6)
        sy = h / 2 - fl * yc / np.where(zc > 1e-6, zc, 1e-6)
        P = V[T]
        n = np.cross(P[:, 1] - P[:, 0], P[:, 2] - P[:, 0])
        nn = np.linalg.norm(n, axis=1); nn[nn == 0] = 1
        n /= nn[:, None]
        view = P.mean(axis=1) - eye
        facing = np.einsum("ij,ij->i", n, view) < 0
        n[~facing] *= -1
        if emissive:
            shade = 0.85 + 0.15 * np.clip(n @ L, 0, 1)
        else:
            shade = 0.35 + 0.65 * np.clip(n @ L, 0, 1) + 0.12 * np.clip(n @ np.array([0.5, 0.3, 0.2]), 0, 1)
        cols = np.clip(np.array(col)[None, :] * shade[:, None], 0, 1)
        for k in range(len(T)):
            i0, i1, i2 = T[k]
            zs = np.array([zc[i0], zc[i1], zc[i2]])
            if (zs <= 1).any():
                continue
            xs = np.array([sx[i0], sx[i1], sx[i2]]); ys = np.array([sy[i0], sy[i1], sy[i2]])
            x0, x1 = max(int(xs.min()), 0), min(int(xs.max()) + 1, w - 1)
            y0, y1 = max(int(ys.min()), 0), min(int(ys.max()) + 1, h - 1)
            if x0 > x1 or y0 > y1:
                continue
            den = (ys[1] - ys[2]) * (xs[0] - xs[2]) + (xs[2] - xs[1]) * (ys[0] - ys[2])
            if abs(den) < 1e-9:
                continue
            gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
            a = ((ys[1] - ys[2]) * (gx - xs[2]) + (xs[2] - xs[1]) * (gy - ys[2])) / den
            b = ((ys[2] - ys[0]) * (gx - xs[2]) + (xs[0] - xs[2]) * (gy - ys[2])) / den
            c = 1 - a - b
            m = (a >= -1e-6) & (b >= -1e-6) & (c >= -1e-6)
            if not m.any():
                continue
            zinv = a / zs[0] + b / zs[1] + c / zs[2]
            z = 1.0 / np.where(zinv > 0, zinv, 1e-9)
            sub = zbuf[y0:y1 + 1, x0:x1 + 1]
            upd = m & (z < sub)
            sub[upd] = z[upd]
            img[y0:y1 + 1, x0:x1 + 1][upd] = cols[k]
    zf = np.where(np.isinf(zbuf), 1e6, zbuf)
    edge = np.zeros_like(zf, bool)
    rel = 0.015
    edge[1:, :] |= np.abs(zf[1:, :] - zf[:-1, :]) > rel * np.minimum(zf[1:, :], zf[:-1, :])
    edge[:, 1:] |= np.abs(zf[:, 1:] - zf[:, :-1]) > rel * np.minimum(zf[:, 1:], zf[:, :-1])
    img[edge] *= 0.35
    im = Image.fromarray((np.clip(img, 0, 1) * 255).astype(np.uint8)).resize((W, H), Image.LANCZOS)
    os.makedirs(OUT, exist_ok=True)
    p = os.path.join(OUT, fname)
    im.save(p, optimize=True)
    print("wrote", p, flush=True)


def colour_of(p):
    n = p["name"]
    if n.startswith("halo_"):
        rc = (int(n[5]), int(n[6]))
        return LIT.get(rc, HALO_OFF), rc in LIT
    if n.startswith("cap_"):
        rc = (int(n[4]), int(n[5]))
        if rc in LIT:
            c = LIT[rc]
            return tuple(0.55 + 0.45 * v for v in c), False
    return p["colour"], False


def explode_offset(name):
    o = np.zeros(3)
    q0 = name.endswith("Q0") or "_Q0_" in name
    cell_q0 = len(name) > 2 and name[-2:].isdigit() and name.split("_")[0] in ("halo", "btn", "cap", "pixel") \
        and int(name[-2]) <= 1 and int(name[-1]) <= 1
    if name.startswith("tile_Q0") or name.startswith("screw_Q0"):
        o += (0, 0, 70)
    if cell_q0:
        if name.startswith("halo_"):
            o += (0, 0, 120)
        if name.startswith(("btn_", "cap_")):
            o += (0, 0, 175)
        if name.startswith("pixel_"):
            o += (0, 0, 95)
    if name.startswith("screw_Q0"):
        o += (0, 0, 25)
    if q0 or cell_q0 or name in ("esp32", "perfboard", "lever_5v", "lever_gnd", "capacitor", "buzzer", "dcjack", "rocker",
                                 "menu", "display") or name.startswith(("screw_perf", "screw_disp")):
        o += (-90, -90, 0)
    return o


def section(shape, x0, x1, y0, y1, z0, z1):
    return shape.intersect(box(x0, x1, y0, y1, z0, z1))


def main():
    only = sys.argv[1:]
    P = assembly.parts()
    mesh = {}
    for p in P:
        col, em = colour_of(p)
        mesh[p["name"]] = (tess(p["shape"].val()), col, em)
    print("tessellated", len(mesh), flush=True)

    def sel(names=None, skip=(), explode=False):
        out = []
        for n, ((V, T), col, em) in mesh.items():
            if names is not None and not n.startswith(tuple(names)):
                continue
            if n.startswith(tuple(skip)):
                continue
            out.append((V + (explode_offset(n) if explode else 0), T, col, em))
        return out

    def sec_job():
        # cross-section through button (0, 1) along its axis plane y = const, looking from -y
        x, y = assembly.cells()[(0, 1)]["xy"]
        out = []
        for p in P:
            n = p["name"]
            if not (n.endswith("01") or n in ("tile_Q0", "tray_Q0")):
                continue
            s = section(p["shape"], x - 45, x + 45, y, y + 60, -70, 20)
            if s.val().Volume() < 1e-6:
                continue
            col, em = colour_of(p)
            V, T = tess(s.val(), 0.04)
            out.append((V, T, col, em))
        render(out, eye=(x - 70, y - 220, -28), target=(x, y + 10, -10), fov=26, fname="detail-halo-section.png",
               light=(-0.3, -0.8, 0.6))

    jobs = {
        "cover": lambda: render(sel(), eye=(380, -560, 430), target=(0, 0, -25), fov=36, fname="cover.png"),
        "exploded": lambda: render(sel(explode=True), eye=(260, -520, 420), target=(-50, -60, 50), fov=36,
                                   fname="exploded.png"),
        "power": lambda: render(sel(skip=("tile_Q0", "screw_Q0", "halo_00", "halo_01", "halo_10", "halo_11", "btn_00",
                                          "btn_01", "btn_10", "btn_11", "cap_00", "cap_01", "cap_10", "cap_11",
                                          "tile_Q1", "tile_Q3", "tile_Q2")),
                                eye=(30, -260, 270), target=(-76, -82, -55), fov=40, fname="detail-power-tray.png",
                                light=(0.2, -0.5, 1.0)),
        "front": lambda: render(sel(), eye=(-120, -420, -10), target=(-74, -148, -36), fov=30, fname="detail-front-panel.png",
                                light=(0.3, -0.9, 0.5)),
        "section": sec_job,
    }
    for k, fn in jobs.items():
        if not only or k in only:
            fn()


if __name__ == "__main__":
    main()
