"""Geometry acceptance for led-button-game-table (originals rule 4). Re-runnable by the reviewer:

    cd cad && ../../../.tools/cq-venv/bin/python export.py && ../../../.tools/cq-venv/bin/python checks/geometry_check.py

Checks
 1. every STL in out/stl is manifold (vertices welded by exact position, every edge shared by exactly two triangles,
    consistent orientation, no degenerate triangles), its bbox equals the CAD part's (tol 0.01 mm), it fits the bed
 2. assembly interference with the buttons at rest and fully pressed: pairwise intersection volume of every part
    pair whose boxes touch; overlaps only where declared (heat-set inserts, self-tapping screws)
 3. every screw has a hole on each listed part whose axis lies <= 0.05 mm from the screw axis (tile screws, wall
    bolts across modules, board screws, display screws); every button axis lines up with its halo hole, tile bore,
    button body and cap; every pixel axis; DC jack and menu button axes
 4. travel: each button cap sampled 0..BTN_TRAVEL in 0.5 mm steps keeps >= MOVE_CLR from every printed part and
    never touches the button housing stand-in
 5. keep-outs (snap clips, terminals with push-on connectors, pixel wires, Dupont housings, board parts, display pins,
    USB and DC plugs) are free of every solid except their owner
 6. layout: lip thickness inside every published panel range, button hole inside the maker tolerance, halo top flush
    and seated on its cone, pixel board under the halo body and LED inside its recess, clip room, cable windows of
    neighbouring modules line up, bed fit, power budget, print estimates
Writes checks/results.json (or results-mutation-<m>.json). Exit code 1 on any failure.
MUTATE=hole|overlap|lip|pixel|join|short breaks the design on purpose; the check must then FAIL (self-test).
"""
import itertools
import json
import math
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
CAD = os.path.dirname(HERE)
sys.path.insert(0, CAD)
os.chdir(CAD)

import cadquery as cq  # noqa: E402
from OCP.BRepAdaptor import BRepAdaptor_Surface  # noqa: E402
from OCP.BRepExtrema import BRepExtrema_DistShapeShape  # noqa: E402
import params  # noqa: E402

MUT = os.environ.get("MUTATE", "")
if MUT == "hole":           # the tile's screw holes 0.1 mm off
    params.TILE_SCREW_DX = 0.1
if MUT == "overlap":        # ESP32 pushed 0.5 mm into its cradle rib
    params.ESP_DROP = 0.5
if MUT == "lip":            # 3.5 mm lip: outside the 1.2-3.0 mm range of the S33 button
    params.LIP_T = 3.5
if MUT == "pixel":          # pixel too far out: its board leaves the halo body
    params.PIXEL_R = 27.5
if MUT == "join":           # north-wall bolt holes moved 1 mm: the modules no longer line up
    params.JOIN_U_N = (22.0, 121.0)
if MUT == "short":          # shallow trays: the push-on terminals hit the floor
    params.H_TOTAL = 52.0
    params.FLOOR_TOP = -params.H_TOTAL + params.FLOOR_T
from params import *  # noqa: E402,F401
import assembly  # noqa: E402
import export  # noqa: E402
import bought as B  # noqa: E402
import parts as PT  # noqa: E402
from geom import box  # noqa: E402

TOL_BBOX = 0.01
TOL_AXIS = 0.05
VOL_EPS = 1e-3
BED = 220.0


def read_stl(path):
    data = open(path, "rb").read()
    tris = []
    if data[:5] == b"solid" and b"facet" in data[:400]:
        verts = [tuple(float(v) for v in line.split()[1:4]) for line in data.decode().splitlines()
                 if line.split()[:1] == ["vertex"]]
        tris = [verts[i:i + 3] for i in range(0, len(verts), 3)]
    else:
        n = struct.unpack("<I", data[80:84])[0]
        for i in range(n):
            v = struct.unpack("<12f", data[84 + 50 * i:84 + 50 * i + 48])
            tris.append([v[3:6], v[6:9], v[9:12]])
    return tris


def stl_check(path):
    tris = read_stl(path)
    idx, faces = {}, []
    for t in tris:
        faces.append([idx.setdefault(v, len(idx)) for v in t])
    degenerate = sum(1 for f in faces if len(set(f)) < 3)
    edges = {}
    for f in faces:
        for a, b in ((f[0], f[1]), (f[1], f[2]), (f[2], f[0])):
            edges.setdefault((min(a, b), max(a, b)), []).append((a, b))
    bad = sum(1 for e in edges.values() if len(e) != 2)
    misoriented = sum(1 for e in edges.values() if len(e) == 2 and e[0] == e[1])
    xs, ys, zs = zip(*idx.keys())
    bb = [min(xs), min(ys), min(zs), max(xs), max(ys), max(zs)]
    return dict(triangles=len(faces), vertices=len(idx), non_manifold_edges=bad, misoriented_edges=misoriented,
                degenerate=degenerate, bbox=[round(v, 4) for v in bb])


def cyl_axes(shape):
    out = []
    for f in shape.Faces():
        if f.geomType() != "CYLINDER":
            continue
        c = BRepAdaptor_Surface(f.wrapped).Cylinder()
        loc, d = c.Location(), c.Axis().Direction()
        out.append(dict(p=(loc.X(), loc.Y(), loc.Z()), d=(d.X(), d.Y(), d.Z()), r=c.Radius()))
    return out


def axis_distance(p0, d0, p1):
    v = [p1[i] - p0[i] for i in range(3)]
    t = sum(v[i] * d0[i] for i in range(3))
    return math.sqrt(sum((v[i] - t * d0[i]) ** 2 for i in range(3)))


def bb_overlap(a, b, m=0.0):
    return not (a.xmax < b.xmin - m or b.xmax < a.xmin - m or a.ymax < b.ymin - m or b.ymax < a.ymin - m or
                a.zmax < b.zmin - m or b.zmax < a.zmin - m)


def inter_vol(a, b):
    try:
        return a.intersect(b).Volume()
    except Exception:  # pragma: no cover
        return float("nan")


def dist(a, b):
    d = BRepExtrema_DistShapeShape(a.wrapped, b.wrapped)
    d.Perform()
    return d.Value()


def best_hole(axes, p, d, dia):
    cands = [c for c in axes if abs(abs(sum(c["d"][i] * d[i] for i in range(3))) - 1) < 1e-6 and abs(2 * c["r"] - dia) < 1e-3]
    return min((axis_distance(p, d, c["p"]) for c in cands), default=None)


def interference(P, fail, tag):
    solids = {p["name"]: p["shape"].val() for p in P}
    boxes = {n: s.BoundingBox() for n, s in solids.items()}
    out, pairs = [], 0
    for a, b in itertools.combinations(sorted(solids), 2):
        if not bb_overlap(boxes[a], boxes[b]):
            continue
        pairs += 1
        v = inter_vol(solids[a], solids[b])
        if v > VOL_EPS or v != v:
            why = assembly.declared(a, b)
            out.append(dict(a=a, b=b, volume_mm3=round(v, 4), declared=why))
            if not why:
                fail.append(f"interference [{tag}] {a}/{b} {v:.4f}")
    return out, solids, pairs


def holes(solids, scr, fail):
    cache, rows = {}, []
    for s in scr:
        row = dict(item=s["name"], parts={})
        for part, dia in s["holes"].items():
            if part not in cache:
                cache[part] = cyl_axes(solids[part])
            o = best_hole(cache[part], s["p"], s["d"], dia)
            ok = o is not None and o <= TOL_AXIS
            row["parts"][part] = dict(hole_d=dia, axis_offset=None if o is None else round(o, 5), ok=ok)
            if not ok:
                fail.append(f"hole {s['name']} on {part} (offset {o})")
        rows.append(row)
    return rows


def estimate(shape):
    vol, area = shape.Volume(), shape.Area()
    skin = min(vol, area * SKIN_MM)
    v = skin + (vol - skin) * INFILL
    return dict(solid_cm3=round(vol / 1000, 1), est_g=round(v / 1000 * PLA_DENSITY, 1),
                est_min=round(v / FLOW_MM3_S / 60, 0))


def main():
    res, fail = dict(ok=True, mutation=MUT), []
    # ------------------------------------------------------------ 1. STL
    shapes = export.printed_shapes()
    st = {}
    for fname, r in shapes.items():
        cad_bb = [round(v, 4) for v in export.tight_bbox(r["shape"])]
        s = stl_check(os.path.join(CAD, "out", "stl", f"{fname}.stl"))
        s["cad_bbox"] = cad_bb
        s["bbox_max_dev"] = round(max(abs(a - b) for a, b in zip(s["bbox"], cad_bb)), 5)
        s["fits_bed"] = (cad_bb[3] - cad_bb[0]) <= BED and (cad_bb[4] - cad_bb[1]) <= BED
        s["qty"] = r["qty"]
        s.update(estimate(r["shape"]))
        st[fname] = s
        if s["non_manifold_edges"] or s["misoriented_edges"] or s["degenerate"]:
            fail.append(f"stl {fname} not manifold")
        if s["bbox_max_dev"] > TOL_BBOX:
            fail.append(f"stl {fname} bbox differs from CAD by {s['bbox_max_dev']}")
        if not s["fits_bed"]:
            fail.append(f"stl {fname} does not fit the bed")
        print("stl", fname, s["non_manifold_edges"], s["bbox_max_dev"], flush=True)
    res["stl"] = st
    tot_g = sum(v["est_g"] * v["qty"] for v in st.values())
    tot_min = sum(v["est_min"] * v["qty"] for v in st.values())
    res["print_total"] = dict(est_g=round(tot_g, 0), est_h=round(tot_min / 60, 1), prints=sum(v["qty"] for v in st.values()))

    # ------------------------------------------------------------ 2. interference, rest + pressed
    P0 = assembly.parts(0.0)
    res["parts"] = len(P0)
    inter0, solids, pairs0 = interference(P0, fail, "rest")
    P1 = assembly.parts(BTN_TRAVEL)
    inter1, solids1, pairs1 = interference(P1, fail, "pressed")
    res["interference"] = dict(rest=inter0, pressed=inter1, pairs_checked=[pairs0, pairs1],
                               undeclared=[f for f in fail if f.startswith("interference")])
    print("interference done", len(inter0), len(inter1), flush=True)

    # ------------------------------------------------------------ 3. holes and axes
    res["holes"] = holes(solids, assembly.screws(), fail)
    worst = max((p["axis_offset"] or 0) for r in res["holes"] for p in r["parts"].values())
    res["holes_worst_offset"] = worst
    print("holes done", len(res["holes"]), worst, flush=True)

    # ------------------------------------------------------------ 4. travel
    printed = [n for n in solids if n.startswith(("halo_", "tile_", "tray_"))]
    trav = dict(steps=0, min_clear=1e9, worst=None)
    cells = assembly.cells()
    for rc, v in sorted(cells.items()):
        x, y = v["xy"]
        nm = f"{rc[0]}{rc[1]}"
        near = [n for n in printed if bb_overlap(solids[n].BoundingBox(), B.button_cap(0).translate((x, y, 0)).val().BoundingBox(), 3.0)]
        for i in range(int(BTN_TRAVEL / 0.5) + 1):
            cap = B.button_cap(0.5 * i).translate((x, y, 0)).val()
            trav["steps"] += 1
            for n in near:
                d = dist(cap, solids[n])
                if d < trav["min_clear"]:
                    trav["min_clear"], trav["worst"] = round(d, 4), (nm, 0.5 * i, n)
            if inter_vol(cap, solids[f"btn_{nm}"]) > VOL_EPS:
                fail.append(f"travel: cap {nm} hits its housing at {0.5 * i} mm")
    if trav["min_clear"] < MOVE_CLR:
        fail.append(f"travel: cap clearance {trav['min_clear']} < {MOVE_CLR} at {trav['worst']}")
    res["travel"] = trav
    print("travel done", trav, flush=True)

    # ------------------------------------------------------------ 5. keep-outs
    ko = []
    boxes = {n: s.BoundingBox() for n, s in solids.items()}
    for name, shape, owners in assembly.keepouts():
        k = shape.val()
        kb = k.BoundingBox()
        hits = []
        for n, s in solids.items():
            if n in owners or not bb_overlap(kb, boxes[n], KEEP_CLR):
                continue
            v = inter_vol(k, s)
            if v > VOL_EPS:
                hits.append((n, round(v, 3)))
        ko.append(dict(name=name, hits=hits))
        if hits:
            fail.append(f"keep-out {name} hit by {hits}")
    res["keepouts"] = dict(count=len(ko), blocked=[k for k in ko if k["hits"]])
    print("keep-outs done", len(ko), flush=True)

    # ------------------------------------------------------------ 6. layout
    lay = {}

    def note(key, val, ok, why=""):
        lay[key] = dict(value=val, ok=bool(ok))
        if not ok:
            fail.append(f"layout {key}: {val} {why}")

    note("lip_in_S33_range_1.2-3.0", LIP_T, 1.2 <= LIP_T <= 3.0)
    note("lip_in_S34_range_2.4-4.2", LIP_T, 2.4 <= LIP_T <= 4.2)
    note("lip_le_S32_max_3.9", LIP_T, LIP_T <= 3.9)
    note("button_hole_30+-0.1_plus_print_comp", BTN_HOLE_D, 29.9 <= BTN_HOLE_D <= 30.2)
    note("flange_covers_lip_rim (flange r > hole r)", BTN_FLANGE_D / 2 - BTN_HOLE_D / 2, BTN_FLANGE_D > BTN_HOLE_D + 2)
    note("clip_room (halo body r - clip r)", round(HALO_BODY_ID / 2 - BTN_CLIP_R, 3), HALO_BODY_ID / 2 - BTN_CLIP_R >= 0.5)
    seat, top = [], []
    for rc, v in sorted(cells.items()):
        nm = f"halo_{rc[0]}{rc[1]}"
        h = solids[nm]
        t = solids[f"tile_Q{v['module']}"]
        seat.append(round(dist(h, t), 4))
        top.append(round(h.BoundingBox().zmax, 4))
    note("halo_seated_on_cone (max gap)", max(seat), max(seat) <= 1e-3)
    note("halo_top_flush (max |z|)", max(abs(z) for z in top), max(abs(z) for z in top) <= 1e-3)
    pr_in = PIXEL_R - PIXEL_D / 2
    pr_out = PIXEL_R + PIXEL_D / 2
    note("pixel_board_inside_halo_body (r in, r out)", [round(pr_in, 3), round(pr_out, 3)],
         pr_in >= HALO_BODY_ID / 2 and pr_out <= HALO_BODY_OD / 2)
    led_hits, led_depth = [], []
    for rc, v in sorted(cells.items()):
        nm = f"{rc[0]}{rc[1]}"
        led_hits.append(round(inter_vol(solids[f"pixel_{nm}"], solids[f"halo_{nm}"]), 4))
        led_depth.append(round(dist(solids[f"pixel_{nm}"], solids[f"halo_{nm}"]), 4))
    note("pixel_led_in_recess (max overlap mm3, max gap)", [max(led_hits), max(led_depth)],
         max(led_hits) <= VOL_EPS and max(led_depth) <= 1e-3)
    note("light_mixing_length (LED top -> halo top)", HALO_H - LED_RECESS[1], HALO_H - LED_RECESS[1] >= 5.0)
    # cable windows: a probe through each shared wall pair at the window must touch neither tray
    win = []
    w0, w1 = WIN_U
    z0, z1 = WIN_Z
    probes = {
        "S": (box(-3, 3, -w1 + 1, -w0 - 1, z0 + 1, z1 - 1), ("tray_Q0", "tray_Q3")),
        "N": (box(-3, 3, w0 + 1, w1 - 1, z0 + 1, z1 - 1), ("tray_Q1", "tray_Q2")),
        "W": (box(-w1 + 1, -w0 - 1, -3, 3, z0 + 1, z1 - 1), ("tray_Q0", "tray_Q1")),
        "E": (box(w0 + 1, w1 - 1, -3, 3, z0 + 1, z1 - 1), ("tray_Q3", "tray_Q2")),
    }
    for k, (pb, trays) in probes.items():
        v = sum(inter_vol(pb.val(), solids[t]) for t in trays)
        win.append(round(v, 4))
    note("cable_windows_line_up (probe overlap mm3 S,N,W,E)", win, max(win) <= VOL_EPS)
    gaps = []
    for a, b in (("tray_Q0", "tray_Q3"), ("tray_Q1", "tray_Q2"), ("tray_Q0", "tray_Q1"), ("tray_Q3", "tray_Q2")):
        gaps.append(round(dist(solids[a], solids[b]), 4))
    note("module_gap (trays side by side)", gaps, all(abs(g - 2 * MOD_GAP) < 1e-3 for g in gaps))
    note("module_fits_bed", MOD - 2 * MOD_GAP, MOD - 2 * MOD_GAP <= BED)
    est_ma = LED_MAX_MA + 500
    note("power_budget_mA (LED cap + ESP32/display/buzzer 500) <= adapter 3000", est_ma, est_ma <= 3000)
    note("pixels_full_white_mA (uncapped, for the docs)", 16 * PIXEL_MA_FULL, True)
    res["layout"] = lay

    res["ok"] = not fail
    res["failures"] = fail
    name = "results.json" if not MUT else f"results-mutation-{MUT}.json"
    with open(os.path.join(HERE, name), "w") as f:
        json.dump(res, f, indent=1, default=str)
    print(json.dumps(dict(ok=res["ok"], parts=res["parts"], failures=fail[:30], travel=trav, holes_worst=worst,
                          print_total=res["print_total"], layout={k: v["value"] for k, v in lay.items()}), indent=1, default=str))
    sys.exit(0 if not fail else 1)


if __name__ == "__main__":
    main()
