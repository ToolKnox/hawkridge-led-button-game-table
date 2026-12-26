# Risks: what only a real build can show

| Id | Risk | What to check on the first build | Design answer so far |
|---|---|---|---|
| R1 | Snap-in clones differ from the Sanwa/Seimitsu drawings (clip reach, housing depth) | Push one button into a printed halo before printing all 16; it must click in and not rotate | Lip 2.8 mm sits inside all three published ranges; `LIP_T` is a parameter (2.4-3.0) |
| R2 | Halo glow uneven with one pixel per button (bright spot over the LED) | Light one halo at 50 % in a dim room | 6.6 mm of translucent PLA above the LED; print the halo in natural/translucent PLA at 100 % infill or 4 walls; a second pixel per halo is a later option |
| R3 | Light bleeds into the clear button or the dark tile | Look from the side at full brightness | Dark PLA for tiles; the flange covers the halo's inner rim |
| R4 | 45 degree halo seat prints rough, halo sits high or rocks | Drop a halo into a tile: top flush within 0.3 mm | 0.2 mm slide clearance on the band; light sanding of the cone |
| R5 | Printed 30.1 mm hole comes out small or large (clips loose or will not enter) | Test print one halo | `BTN_HOLE_D` parameter |
| R6 | TM1637 module dimensions and pin side ASSUMED | Hold the module against the window before screwing | Window 0.3 mm clearance; posts are parameters in `DISP` |
| R7 | DC jack thread ASSUMED (11.2 mm hole, DC-099) and rating | Package card picks a jack whose listing states the hole and >= 3 A | Hole is a parameter; jack checked in the package card (rule 21) |
| R8 | 3.3 V supply to the TM1637 is not used; the module runs at 5 V through the buffer; module pull-ups/caps may slow edges | `test display` shows 8888 | 20 us bit half-period, write-only |
| R9 | Long button wires (up to about 300 mm) pick up noise | `test buttons` with all modules joined | Internal pull-ups, 10 ms debounce; twisted pair with the ground chain if needed |
| R10 | Tray floors 148 x 148 can warp | Check flatness after printing | Brim; feet under each corner |
| R11 | Wiring effort and service loops between modules | Leave 100 mm slack through each cable window | Windows 44 mm wide, roof 45 degrees |
| R12 | Players slap hard: tile plate flex between cups | Press the tile centre after assembly | Ribs between the cups; halo cone carries the load into the tile |
| R13 | WS2812B frames glitch while the Wi-Fi access point is busy (the RMT refills its 2 memory blocks from an interrupt) | Start the access point, open the page and run `test leds`; watch for wrong colours further down the chain | Frames are re-sent only on change; if glitches show, raise the RMT memory blocks in `railUp()` or leave Wi-Fi off |
| R14 | A weak adapter or thin wires sag below 4.2 V at full brightness and the firmware pauses the game | `state` prints the rail mV; run the attract animation at 100 % and read it | 1500 mA LED cap; use the 5 V 3 A adapter and the 22 AWG rail wires from the BOM; thresholds in `config.h` |
