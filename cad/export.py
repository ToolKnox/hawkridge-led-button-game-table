"""Export STL + STEP per printed part (print orientation, mm) and the assembly STEP (assembly frame, buttons at rest).

Run: ../../../.tools/cq-venv/bin/python export.py   (from cad/)
Writes out/stl/*.stl, out/step/*.step, out/step/led-button-game-table-assembly.step, out/manifest.json
"""
import json
import os
import cadquery as cq
from OCP.Bnd import Bnd_Box
from OCP.BRepBndLib import BRepBndLib
from params import *
import assembly
import parts

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "out")

# printed file -> (maker, print orientation, quantity, flip upside down, material)
PRINTED = {
    "top-tile": (parts.tile, "top face on the bed (cups and ribs up)", 4, True, "PLA, dark colour"),
    "tray": (lambda: parts.tray(False), "floor on the bed (open top up)", 3, False, "PLA, dark colour"),
    "power-tray": (lambda: parts.tray(True), "floor on the bed (open top up)", 1, False, "PLA, dark colour"),
    "halo-ring": (parts.halo, "top face on the bed (LED recess up)", 16, True, "PLA, translucent natural/white"),
}


def tight_bbox(shape):
    b = Bnd_Box()
    BRepBndLib.AddOptimal_s(shape.wrapped, b, False, False)
    return list(b.Get())  # xmin, ymin, zmin, xmax, ymax, zmax


def to_print(shape, flipped):
    s = shape.rotate((0, 0, 0), (1, 0, 0), 180) if flipped else shape
    bb = tight_bbox(s)
    return s.translate((-(bb[0] + bb[3]) / 2, -(bb[1] + bb[4]) / 2, -bb[2]))


def printed_shapes():
    res = {}
    for fname, (fn, orient, qty, fl, mat) in PRINTED.items():
        res[fname] = dict(shape=to_print(fn().val(), fl), orient=orient, qty=qty, material=mat)
    return res


def main():
    os.makedirs(os.path.join(OUT, "stl"), exist_ok=True)
    os.makedirs(os.path.join(OUT, "step"), exist_ok=True)
    res = printed_shapes()
    man = {}
    for fname, r in res.items():
        s = r["shape"]
        stl = os.path.join(OUT, "stl", f"{fname}.stl")
        stp = os.path.join(OUT, "step", f"{fname}.step")
        cq.exporters.export(s, stl, tolerance=0.01, angularTolerance=0.1)
        cq.exporters.export(s, stp)
        bb = tight_bbox(s)
        man[fname] = dict(stl=os.path.relpath(stl, HERE), step=os.path.relpath(stp, HERE), orientation=r["orient"],
                          qty=r["qty"], material=r["material"], bbox=[round(v, 4) for v in bb],
                          volume_mm3=round(s.Volume(), 2), area_mm2=round(s.Area(), 2))
        print(fname, man[fname]["bbox"], man[fname]["volume_mm3"], flush=True)
    P = assembly.parts()
    asm = cq.Assembly(name="led-button-game-table")
    for p in P:
        asm.add(p["shape"], name=p["name"], color=cq.Color(*p["colour"]))
    asm.save(os.path.join(OUT, "step", "led-button-game-table-assembly.step"))
    man["_assembly"] = dict(step="out/step/led-button-game-table-assembly.step", parts=len(P), pose="buttons at rest")
    with open(os.path.join(OUT, "manifest.json"), "w") as f:
        json.dump(man, f, indent=1)
    print(json.dumps(man, indent=1))


if __name__ == "__main__":
    main()
