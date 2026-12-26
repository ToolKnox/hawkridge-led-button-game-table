"""Every dimension of the LED button game table (mm, degrees). A builder may change any value here and re-run
export.py and checks/geometry_check.py. Bought-part values cite docs/sources.md (S-ids); values marked ASSUMED are
not from a maker drawing and are listed in docs/risks.md.

Assembly frame: z = 0 is the top face of the tiles (= the seat of the button flanges), the table surface is at
z = -H_TOTAL. The 4 x 4 button grid is centred on the z axis. Player 1 sits at -y (front, display side), player 2
at +y. The table is four identical modules (quadrants); the canonical quadrant Q0 is front-left (x < 0, y < 0) and
holds the electronics ("power tray"). Q1 = back-left, Q2 = back-right, Q3 = front-right; module k is Q0 turned by
-90 * k degrees about z (Q3 = Q0 turned +90, Q2 = 180, Q1 = 270 = -90).
"""

# ---------------------------------------------------------------- shared clearances (docs/design-rules.md)
M3_CLEAR = 3.4            # ISO 273 medium (S10)
M3_INSERT_HOLE = 4.0      # heat-set insert pilot (S11)
M3_INSERT_DEPTH = 7.0     # insert length 5.7 + 1.3
INSERT_OD = 4.4           # stand-in OD (knurl 4.4-4.6), overlaps the 4.0 pilot by design ("melt-in")
INSERT_L = 5.7
M3_HEAD_D = 5.5           # ISO 4762 dk max (S28)
M3_HEAD_H = 3.0           # ISO 4762 k max (S28)
M3_CBORE_D = 6.0          # counterbore for an M3 socket head (head 5.5 + 0.25 per side)
M3_CBORE_H = 3.2          # head 3.0 + 0.2: the head sits flush below the tile top
M3_NUT_AF = 5.5           # ISO 4032 M3 nut s (S31)
M3_NUT_M = 2.4            # ISO 4032 M3 nut m max (S31)
M2_PILOT = 1.7            # pilot for M2 self-tapping screws (O5 rule)
M2_SCREW_D = 2.0
M2_HEAD_D = 3.8           # ASSUMED pan head of M2 self-tapping screws (O5 value)
M2_HEAD_H = 1.4
SLIDE_CLR = 0.2           # sliding fit per side (boards in frames, halo ring in the tile bore)
LOOSE_CLR = 0.3           # loose locating fit per side (tile boss in the tray corner, modules side by side)
MOVE_CLR = 1.0            # moving clearance, checked by sampling the button travel
KEEP_CLR = 0.5            # minimum gap between a keep-out (connector, wires) and any solid

# ---------------------------------------------------------------- grid and modules
N = 4                     # 4 x 4 buttons
PITCH = 74.0              # button pitch (both axes)
MOD = 2 * PITCH           # module (quadrant) size 148 x 148 (fits a 220 x 220 bed)
MOD_GAP = 0.1             # each tray/tile outline stays this far inside its quadrant (0.2 mm between modules)
H_TOTAL = 66.0            # table surface -> tile top

# ---------------------------------------------------------------- arcade button (S32 Sanwa OBSC-30 spec, S33 Seimitsu PS-14-G drawing)
BTN_HOLE_D = 30.1         # panel hole: maker spec 30 +-0.1 (S32, S33); +0.1 because printed holes come out small
BTN_FLANGE_D = 34.5       # flange (S33; the Sanwa-type OBSC is 33, S35) -> the larger value is the envelope
BTN_FLANGE_H = 2.5        # ASSUMED flange thickness above the panel (inside the 5.2 total of S33)
BTN_CAP_D = 26.2          # plunger cap (S33)
BTN_ABOVE = 5.2           # cap top above the panel (S33)
BTN_TRAVEL = 4.0          # ASSUMED plunger travel (checked: the cap never reaches the halo)
BTN_BODY_D = 29.8         # housing below the panel (S33)
BTN_BODY_DEPTH = 21.0     # ASSUMED housing bottom below the panel seat (scaled from S33)
BTN_SW_W = 12.0           # ASSUMED switch block width/depth under the housing
BTN_DEPTH = 33.2          # panel seat -> terminal tips (S33)
BTN_CLIP_R = 17.5         # keep-out radius of the snap clips under the panel (ASSUMED, clips spring past the 30 hole)
BTN_CLIP_DEPTH = 10.0     # clip keep-out depth below the lip
LIP_T = 2.8               # halo lip = the "panel" the snap clips grip: Seimitsu 1.2-3.0 (S33), Sanwa <= 3.9 (S32),
                          # Sanwa-type 2.4-4.2 (S34) -> 2.8 sits inside every published range
QD_KEEP = (20.0, 12.0, 16.0)   # ASSUMED keep-out under the terminals for 2.8 mm push-on terminals + wire bend (x, y, z)

# ---------------------------------------------------------------- halo ring (translucent print) and tile
# The halo is a translucent ring around each button. Its top is flush with the tile top; the button flange covers its
# inner rim, which is also the "panel" the snap clips grip. It hangs in the tile on a 45 degree cone (prints without
# supports both ways up). One pixel is glued to the halo's underside, its LED in a square recess.
HALO_OD = 64.0            # top band (visible glow from the flange edge r 17.25 to r 32)
HALO_TOP_H = 2.0          # height of the top band before the cone
HALO_BODY_OD = 59.6       # below the 45 degree cone (cone height (64 - 59.6) / 2 = 2.2)
HALO_BODY_ID = 37.0       # body inner diameter under the lip (clip keep-out 35 + 1 mm per side)
HALO_H = 8.0              # top -> underside (light mixing length above the LED)
LED_RECESS = (5.4, 1.4)   # square recess for the 5050 LED (side, depth) in the halo underside
TILE_T = 3.0              # tile top plate
TILE_BORE_D = HALO_OD + 2 * SLIDE_CLR      # 64.4 around the halo top band; the cone is the halo seat (contact)
CONE_Z = (-HALO_TOP_H, -HALO_TOP_H - (HALO_OD - HALO_BODY_OD) / 2)   # -2.0 .. -4.2
CUP_ID = HALO_BODY_OD + 2 * SLIDE_CLR      # 60.0 below the cone
CUP_WALL = 1.6
CUP_OD = TILE_BORE_D + 2 * CUP_WALL        # 67.6
CUP_BOTTOM = -5.0         # cups hold the cone; the halo body hangs below the tile
RIB_T = 2.0               # stiffening ribs between the cups (under the plate)
PIXEL_D = 10.0            # WS2812B pixel on a round 10 mm board, 3 mm incl. the LED (S36 listing data, ASSUMED)
PIXEL_T = 3.0
PIXEL_PCB_T = 1.6
PIXEL_LED = (5.0, 5.0, 1.4)   # WS2812B 5050 package (S37: 5.0 x 5.0; height to the 3 mm total)
PIXEL_R = 24.15           # pixel centre radius (board 19.15..29.15 inside the halo body 18.5..29.8)
PIXEL_ANGLE = 45.0        # direction of the pixel from the button axis in the module frame (deg from +x)
PIXEL_WIRE_KEEP = (8.0, 10.0)   # dia, depth: keep-out under each pixel board for its three wires

# ---------------------------------------------------------------- trays
WALL = 2.0                # tray walls (>= 1.6 rule)
FLOOR_T = 2.4
TRAY_TOP = -TILE_T        # the tile plate sits on the wall tops
BOSS = 10.0               # corner boss (square) for the tile screws
TILE_BOSS_H = 3.0         # tile boss under the plate (counterbore for the socket head); sits on the tray boss
TRAY_BOSS_TOP = TRAY_TOP - TILE_BOSS_H     # -6
TRAY_BOSS_H = 10.0        # boss height below its top, then a 45 degree gusset into the corner
GUSSET_DROP = 14.0
SCREW_IN = WALL + BOSS / 2                 # tile screw axis from the outer faces
TILE_SCREW_L = 8.0        # M3 x 8 ISO 4762 (tip stays above the pilot bottom)
JOIN_U = (22.0, 120.0)    # wall bolts on both inner walls: distance from the table centre along the wall
JOIN_U_N = JOIN_U          # north-wall copy of JOIN_U (must stay equal; the "join" self-test changes it)
JOIN_Z = -34.0
JOIN_SCREW_L = 10.0       # M3 x 10 ISO 4762 + ISO 4032 nut
WIN_U = (52.0, 96.0)      # cable window in both inner walls (same u on every module, so windows line up)
WIN_Z = (-58.0, -40.0)    # vertical part; 45 degree roof above it
FOOT_D = 12.7             # ASSUMED self-adhesive bumper 12.7 x 3.5 (stand-in, 4 per tray)
FOOT_H = 3.5

# ---------------------------------------------------------------- power tray (Q0) electronics, module frame = assembly frame
FLOOR_TOP = -H_TOTAL + FLOOR_T             # -63.6
ESP_L = 62.74             # ESP32-S3-DevKitC-1 v1.1 (S17)
ESP_W = 25.40
ESP_PCB_T = 1.6
ESP_PIN_IN = 1.27         # header rows 1.27 in from the long edges (S17)
ESP_TAIL = 2.5            # ASSUMED pin tails below the PCB
ESP_USB_GAP = 2.0         # USB end of the PCB -> inner face of the west wall
ESP_YC = -74.0            # between button rows 0 and 1
ESP_RIB = (12.0, 4.0)     # cradle: centre rib (width, height) between the pin rows
ESP_SIDE_H = 7.6          # cradle side walls (from the floor)
DUPONT_H = 14.5           # ASSUMED Dupont housing above the header pins (keep-out)
USB_SLOT = (24.0, 10.0)   # west wall slot (width along y, height) in front of both USB-C receptacles

PERF = dict(w=20.0, l=80.0, t=1.6, x0=-78.0, y0=-136.0, hole_in=2.0, hole_d=2.0, post_h=5.0, post_d=5.0)  # ASSUMED 2 x 8 cm board
PERF_KEEP_H = 12.0        # DIP socket + chip + parts above the board (keep-out)
LEVER = (21.8, 26.4, 14.4)    # 5-port lever connector, measured listing size (pitfall 100, O9 lever_fit) (x, y, z)
LEVERS = ((-51.0, -92.0), (-27.0, -92.0))   # lower-left corner of the 5 V and GND lever connectors
FRAME_T, FRAME_H = 1.6, 3.0   # locating frames on the floor
CAP = dict(d=10.0, h=16.0, x=-15.0, y=-53.0)   # 1000 uF 10 V radial (ASSUMED 10 x 16)
BUZZ = dict(w=18.5, l=15.0, t=1.6, d=12.0, h=8.0, x0=-143.0, y0=-143.0)   # KY-006 type piezo module (ASSUMED)

DCJACK = dict(y=-82.0, z=-24.0, hole=11.2, flange_d=15.0, body_d=10.8, body_l=16.0, nut_af=14.0)  # west wall (ASSUMED DC-099 "open hole 11 mm")
ROCKER = dict(y=-62.0, z=-24.0, w=9.1, h=13.9)   # west wall cut-out (S8: 9-9.1 x 13.7-14), long side vertical
MENU = dict(x=-12.0, z=-40.0, hole=12.2, nut_d=16.0, body_d=12.0, body_l=20.0, cap_d=14.0)   # front wall, ASSUMED 12 mm momentary
DISP = dict(xc=-74.0, zc=-36.0, pcb=(42.0, 24.0, 1.2), face=(30.0, 14.0, 7.2), hole_in=2.5, hole_d=2.2,
            win_clr=0.3, post=5.0)       # TM1637 0.36 in 4-digit module (ASSUMED)
DISP_PIN_KEEP = (10.0, 12.0, 18.0)       # keep-out at the module's pin end (x, z, y depth)

# ---------------------------------------------------------------- self-test hooks (0 in the real design)
TILE_SCREW_DX = 0.0       # moves the tile's screw holes only ("hole" self-test)
ESP_DROP = 0.0            # drops the ESP32 into its cradle ("overlap" self-test)

# ---------------------------------------------------------------- firmware-relevant (docs/firmware-spec.md)
LED_MAX_MA = 1500         # firmware cap of the estimated LED current
PIXEL_MA_FULL = 60        # one pixel at full white (S38)

# ---------------------------------------------------------------- print estimate (no slicer here; docs/build-guide.md)
PLA_DENSITY = 1.24
SKIN_MM = 1.2             # 3 perimeters x 0.4
INFILL = 0.20
FLOW_MM3_S = 8.0
