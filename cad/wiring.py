"""Wiring diagram generator (our own SVG) + pin-map single source for the LED button game table.

Run: python3 cad/wiring.py   -> docs/wiring.svg ; checks that the docs/firmware-spec.md pin table == PINS, the
build-guide pin table == PINS, the pixel chain visits every cell once, and no lever connector row carries more
conductors than it has ports (pitfall 100). Exit code 1 on a mismatch.
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

N = 4
# grid cell (r, c): r = 0 is the row nearest player 1 (display side), c = 0 is player 1's left
BTN_GPIO = [4, 5, 6, 7, 15, 16, 17, 18, 8, 9, 10, 11, 12, 13, 14, 21]       # index 4 * r + c

# ESP32-S3-DevKitC-1 GPIO -> (signal, module, module pin)
PINS = {"GPIO%d" % g: ("BTN_%d%d" % divmod(i, N), "Arcade button %d%d" % divmod(i, N), "terminal A (other terminal to the button ground chain)")
        for i, g in enumerate(BTN_GPIO)}
PINS.update({
    "GPIO1": ("VSENSE", "Board divider", "mid-point of 10k / 10k from the 5 V rail"),
    "GPIO2": ("LED_DATA", "74AHCT125", "pin 2 (1A); 1Y pin 3 -> 330 ohm -> pixel 00 DIN"),
    "GPIO39": ("TM_CLK", "74AHCT125", "pin 5 (2A); 2Y pin 6 -> display CLK"),
    "GPIO40": ("TM_DIO", "74AHCT125", "pin 9 (3A); 3Y pin 8 -> display DIO"),
    "GPIO41": ("BUZZER", "Piezo buzzer module", "S pin"),
    "GPIO42": ("MENU", "Menu button", "one terminal (other terminal to GND)"),
})
ORDER = ["GPIO1", "GPIO2", "GPIO39", "GPIO40", "GPIO41", "GPIO42"] + ["GPIO%d" % g for g in BTN_GPIO]
FORBIDDEN = {0, 3, 45, 46, 19, 20, 43, 44, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 48}   # straps, USB, UART0, flash/PSRAM, RGB LED


def chain():
    """Pixel chain order: serpentine, row 0 left -> right, row 1 right -> left, ... (k -> (r, c))."""
    out = []
    for r in range(N):
        cols = range(N) if r % 2 == 0 else range(N - 1, -1, -1)
        out += [(r, c) for c in cols]
    return out


AHCT = [   # pin, name, connection (SN74AHCT125N, S39 pinout)
    (1, "1OE", "GND (buffer 1 on)"), (2, "1A", "GPIO2 LED_DATA"), (3, "1Y", "330 ohm -> pixel 00 DIN"),
    (4, "2OE", "GND"), (5, "2A", "GPIO39 TM_CLK"), (6, "2Y", "display CLK"), (7, "GND", "GND"),
    (8, "3Y", "display DIO"), (9, "3A", "GPIO40 TM_DIO"), (10, "3OE", "GND"), (11, "4Y", "not connected"),
    (12, "4A", "GND (unused input tied low)"), (13, "4OE", "5 V (buffer 4 off)"), (14, "VCC", "5 V + 100 nF to GND"),
]
LEVERS = {   # 5-port lever connectors: conductors (pitfall 100)
    "5V lever": ["rocker out", "1N5819 anode (cathode to ESP32 5V pin)", "board 5 V (74AHCT125 VCC, divider top, display VCC)",
                 "pixel 00 VDD (chain 5 V)", "1000 uF capacitor +"],
    "GND lever": ["DC jack -", "ESP32 GND", "board GND (74AHCT125, divider, display GND)", "pixel 00 GND (chain GND)",
                  "1000 uF capacitor -"],
}
LEVER_PORTS = 5
SHORT = {"5V lever": ["rocker out", "1N5819 anode", "board 5 V (74AHCT125, divider, display)", "pixel 00 VDD", "capacitor +"],
         "GND lever": ["DC jack -", "ESP32 GND", "board GND", "pixel 00 GND", "capacitor -"]}


def check_pins():
    ok = True
    nums = [int(p[4:]) for p in PINS]
    if len(set(nums)) != len(nums) or set(nums) & FORBIDDEN:
        print("PIN CONFLICT", sorted(set(nums) & FORBIDDEN))
        ok = False
    vs = [int(p[4:]) for p, v in PINS.items() if v[0] == "VSENSE"]
    if len(vs) != 1 or not 1 <= vs[0] <= 10:          # ADC1 is GPIO1-10 (S17b)
        print("VSENSE not on an ADC1 pin", vs)
        ok = False
    ch = chain()
    if sorted(ch) != [(r, c) for r in range(N) for c in range(N)]:
        print("CHAIN does not visit every cell once")
        ok = False
    for name, cons in LEVERS.items():
        print(f"{name}: {len(cons)} conductors / {LEVER_PORTS} ports")
        if len(cons) > LEVER_PORTS:
            ok = False
    print("pins:", len(PINS), "ok" if ok else "FAIL")
    return ok


def check_spec():
    spec = open(os.path.join(ROOT, "docs", "firmware-spec.md"), encoding="utf-8").read()
    rows = re.findall(r"^\|\s*(GPIO\d+)\s*\|\s*`?(\w+)`?\s*\|", spec, re.M)
    got = {p: s for p, s in rows}
    want = {p: v[0] for p, v in PINS.items()}
    if got != want:
        print("PIN MAP MISMATCH spec vs wiring.py", sorted(set(got.items()) ^ set(want.items())))
        return False
    m = re.search(r"CHAIN\s*=\s*\{([^}]*)\}", spec)
    want_chain = ", ".join(str(4 * r + c) for r, c in chain())
    if not m or re.sub(r"\s+", " ", m.group(1)).strip() != want_chain:
        print("CHAIN MISMATCH spec vs wiring.py", m.group(1) if m else None, "want", want_chain)
        return False
    print("pin map + chain: firmware-spec.md == wiring.py (", len(want), "pins )")
    return True


def check_guide():
    guide = open(os.path.join(ROOT, "docs", "build-guide.md"), encoding="utf-8").read()
    rows = dict((p, t.strip()) for p, t in re.findall(r"^\|\s*(GPIO\d+)\s*\|\s*([^|]+)\|", guide, re.M))
    bad = []
    for pin, (sig, mod, mp) in PINS.items():
        if mod.lower() not in rows.get(pin, "").lower():
            bad.append((pin, mod, rows.get(pin)))
    extra = sorted(set(rows) - set(PINS))
    print("guide pin table:", "OK" if not bad and not extra else (bad, extra))
    return not bad and not extra


def esc(s):
    return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


def svg():
    W, H = 1500, 1080
    o = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}" '
         'font-family="Helvetica, Arial, sans-serif" font-size="13">',
         f'<rect width="{W}" height="{H}" fill="#ffffff"/>']

    def t(x, y, s, **kw):
        a = " ".join(f'{k.replace("_", "-")}="{v}"' for k, v in kw.items())
        o.append(f'<text x="{x}" y="{y}" {a}>{esc(s)}</text>')

    def box(x, y, w, h, title, fill):
        o.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="8" fill="{fill}" stroke="#333" stroke-width="1.5"/>')
        t(x + w / 2, y + 20, title, text_anchor="middle", font_weight="bold")

    def wire(x1, y1, x2, y2, col, mx, w=2.0):
        o.append(f'<path d="M{x1},{y1} H{mx} V{y2} H{x2}" fill="none" stroke="{col}" stroke-width="{w}"/>')
        o.append(f'<circle cx="{x1}" cy="{y1}" r="3" fill="{col}"/><circle cx="{x2}" cy="{y2}" r="3" fill="{col}"/>')

    t(30, 40, "LED button game table - wiring", font_size="20", font_weight="bold")
    t(30, 64, "Pin map is the single source for firmware-spec.md and the build guide. No mains anywhere: "
              "plug-in 5 V 3 A adapter only. All grounds are common.", font_size="12")
    # ESP32
    ex, ey, ew, eh = 560, 100, 280, 700
    box(ex, ey, ew, eh, "ESP32-S3-DevKitC-1", "#e3f1f6")
    py = {}
    btn_pins = ["GPIO%d" % g for g in BTN_GPIO]
    for i, p in enumerate(btn_pins):
        y = ey + 60 + i * 34
        py[p] = y
        t(ex + 8, y + 4, f"{p} {PINS[p][0]}")
    right = ["GPIO2", "GPIO39", "GPIO40", "GPIO1", "GPIO41", "GPIO42"]
    for i, p in enumerate(right):
        y = ey + 80 + i * 60
        py[p] = y
        t(ex + ew - 8, y + 4, f"{PINS[p][0]} {p}", text_anchor="end")
    t(ex + ew / 2, ey + eh - 64, "5V pin (from the 1N5819 cathode)", text_anchor="middle", font_size="12")
    t(ex + ew / 2, ey + eh - 40, "GND pins (button chain, buzzer, menu)", text_anchor="middle", font_size="12")
    t(ex + ew / 2, ey + eh - 16, "USB-C: flashing and console only", text_anchor="middle", font_size="12")
    # buttons
    bx, by = 40, 100
    box(bx, by, 420, 660, "16 arcade buttons (30 mm, snap-in)", "#fff4cc")
    for i, p in enumerate(btn_pins):
        r, c = divmod(i, N)
        y = by + 60 + i * 34
        t(bx + 12, y + 4, f"button {r}{c}  (row {r}, column {c})  terminal A")
        wire(bx + 420, y, ex, py[p], "#2a6a2a", mx=480 + (i % 4) * 14, w=1.6)
    t(bx + 12, by + 618, "terminal B of all 16: one daisy-chained ground wire", font_size="12")
    t(bx + 12, by + 636, "to an ESP32 GND pin (internal pull-ups, pressed = LOW)", font_size="12")
    # board (perfboard)
    kx, ky = 940, 100
    box(kx, ky, 520, 330, "Level board (2 x 8 cm prototype board)", "#f0e6d8")
    for i, (pin, nm, con) in enumerate(AHCT):
        t(kx + 12, ky + 46 + i * 17, f"74AHCT125 pin {pin} {nm}: {con}", font_size="12")
    t(kx + 12, ky + 46 + 14 * 17 + 8, "Divider: 5 V - 10k - GPIO1 - 10k - GND, 100 nF GPIO1 to GND", font_size="12")
    t(kx + 12, ky + 46 + 15 * 17 + 8, "5.0 V on the rail reads 2.5 V at GPIO1", font_size="12")
    for p in ("GPIO2", "GPIO39", "GPIO40", "GPIO1"):
        wire(ex + ew, py[p], kx, py[p], "#d07000", mx=880 + ["GPIO2", "GPIO39", "GPIO40", "GPIO1"].index(p) * 12)
    # pixels + display
    box(940, 460, 250, 150, "16 WS2812B pixels", "#e6f6e6")
    t(950, 500, "chain: 00 01 02 03 13 12 11 10", font_size="12")
    t(950, 518, "20 21 22 23 33 32 31 30", font_size="12")
    t(950, 540, "DOUT of one -> DIN of the next;", font_size="12")
    t(950, 558, "5 V and GND daisy-chained (22 AWG)", font_size="12")
    t(950, 576, "one pixel glued under each halo", font_size="12")
    box(1210, 460, 250, 150, "TM1637 4-digit display", "#e6e6f6")
    t(1220, 500, "VCC 5 V, GND from the board", font_size="12")
    t(1220, 518, "CLK from 74AHCT125 2Y (pin 6)", font_size="12")
    t(1220, 536, "DIO from 74AHCT125 3Y (pin 8)", font_size="12")
    t(1220, 554, "write-only: firmware never reads DIO", font_size="12")
    o.append('<path d="M1060,430 V460 M1330,430 V460" stroke="#d07000" stroke-width="2" fill="none"/>')
    box(940, 640, 250, 90, "Piezo buzzer module", "#eeeeee")
    t(950, 680, "S to GPIO41, - to ESP32 GND", font_size="12")
    t(950, 698, "middle pin not used", font_size="12")
    wire(ex + ew, py["GPIO41"], 940, 676, "#555555", mx=900)
    box(1210, 640, 250, 90, "Menu button (12 mm)", "#f6d0d0")
    t(1220, 680, "one terminal to GPIO42", font_size="12")
    t(1220, 698, "other terminal to GND", font_size="12")
    o.append(f'<path d="M{ex + ew},{py["GPIO42"]} H920 V750 H1335 V730" fill="none" stroke="#555555" stroke-width="2"/>')
    # power chain
    pyy = 920
    box(20, pyy - 50, 190, 100, "5 V 3 A adapter", "#dddddd")
    t(30, pyy + 12, "plug-in, 5.5 x 2.1 mm,", font_size="11")
    t(30, pyy + 28, "centre positive, regulated", font_size="11")
    box(240, pyy - 50, 170, 100, "Panel DC jack", "#dddddd")
    t(250, pyy + 12, "rated 3 A or more", font_size="11")
    box(440, pyy - 50, 150, 100, "Rocker switch", "#f6d0d0")
    box(620, pyy - 50, 260, 100, "5V lever connector (5 ports)", "#f6e1e1")
    for i, c in enumerate(SHORT["5V lever"]):
        t(628, pyy - 14 + i * 13, c, font_size="10")
    box(910, pyy - 50, 170, 100, "1000 uF 10 V", "#eeeeee")
    t(920, pyy + 12, "across the two levers", font_size="11")
    box(1110, pyy - 50, 160, 100, "Diode 1N5819", "#eeeeee")
    t(1120, pyy + 12, "band towards the ESP32", font_size="11")
    box(1290, pyy - 50, 190, 100, "GND lever (5 ports)", "#e0e0f6")
    for i, c in enumerate(SHORT["GND lever"]):
        t(1296, pyy - 14 + i * 13, c, font_size="10")
    for a, b in ((210, 240), (410, 440), (590, 620), (880, 910), (1080, 1110)):
        o.append(f'<path d="M{a},{pyy} H{b}" stroke="#c00000" stroke-width="3" fill="none"/>')
    o.append(f'<path d="M1190,{pyy - 50} V{ey + eh - 68} H{ex + ew}" stroke="#c00000" stroke-width="3" fill="none"/>')
    t(20, pyy + 80, "22 AWG from the jack through the switch to the lever connectors and along the pixel chain. The ESP32 "
                    "gets 5 V only through the diode, so a USB cable never feeds the LEDs.", font_size="12")
    t(20, pyy + 98, "Firmware keeps LED_DATA, TM_CLK and TM_DIO low while VSENSE reads no 5 V rail (USB-only), so the "
                    "unpowered 74AHCT125 is never driven.", font_size="12")
    o.append("</svg>")
    path = os.path.join(ROOT, "docs", "wiring.svg")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    open(path, "w").write("\n".join(o))
    print("wrote", path)


if __name__ == "__main__":
    svg()
    ok = check_pins()
    if os.path.exists(os.path.join(ROOT, "docs", "build-guide.md")):
        ok &= check_guide()
    if os.path.exists(os.path.join(ROOT, "docs", "firmware-spec.md")):
        ok &= check_spec()
    sys.exit(0 if ok else 1)
