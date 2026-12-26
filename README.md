# LED Button Game Table - 16 Lit Arcade Buttons, Five Games

![CAD render of the whole table: four printed modules, 16 clear arcade buttons in glowing halo rings and the score display at the front](renders/cover.png)

A tabletop game table with a 4 x 4 grid of clear 30 mm arcade buttons. Every button sits in a printed translucent halo ring that glows in any colour from one WS2812B pixel underneath, and a 4-digit display at the front shows the countdown and the score. Five games are built in: whack-a-mole, memory and lights out for one player, reaction duel and tug of war for two players. An ESP32-S3 board runs everything and can also serve a small game page to your phone over its own Wi-Fi. About 296 x 296 x 66 mm, powered by a 5 V 3 A plug-in adapter.

Designed by Hawkridge. The printed parts and firmware are new and have not yet been printed or built; the firmware is compile- and unit-tested and simulated. A Hawkridge original design.

## Install and build guide

The firmware is in `firmware/led_button_game_table/` (written by Hawkridge, MIT licence; `firmware/README.md` lists every setting, console command and web API call). It compiles for the ESP32-S3 and passes its host unit tests in `firmware/host-tests/` (GitHub Actions runs both on every change), but it has not been run on a physical build yet. The print files (STL, already in print orientation) are in `print-files/`; the CadQuery source of every part is in `cad/` with all dimensions in `cad/params.py`, and STEP files of every part and of the whole table are in `cad/out/step/`. Paths in the guide below are relative to this repository.

### What to check on your first build

- Print one halo ring and push one button into it before printing the rest: it must click in and sit firm (risk R1, R5).
- Light one halo in a dim room and judge the glow (R2).
- Measure 5.0 V at the lever connectors before plugging in the ESP32 (step 10).
- Hold the display module against its window before screwing it in (R6).

### What you need

The Bill of Material lists every bought part. You also print 24 parts (table below) and need about
990 g of PLA (27.8 h, estimated from volume, not sliced).

### 1. Print the parts

| File | Print | Material | Orientation | Est. g each | Est. min each | Size mm |
|---|---|---|---|---|---|---|
| top-tile.stl | 4 | PLA, dark colour | top face on the bed (cups and ribs up) | 42.7 | 72 | 147.8 x 147.8 x 6.0 |
| tray.stl | 3 | PLA, dark colour | floor on the bed (open top up) | 153.4 | 258 | 147.8 x 147.8 x 63.0 |
| power-tray.stl | 1 | PLA, dark colour | floor on the bed (open top up) | 159.3 | 268 | 147.8 x 147.8 x 63.0 |
| halo-ring.stl | 16 | PLA, translucent natural/white | top face on the bed (LED recess up) | 12.5 | 21 | 64.0 x 64.0 x 8.0 |

Settings: 0.2 mm layers, 3 walls, 20 % infill for tiles and trays; halos in translucent natural PLA with 4 walls or
100 % infill so they glow evenly. No supports. Use a brim on the trays (148 x 148 mm floors).

### 2. Melt in the inserts

Press an M3 insert into each of the four corner bosses of every tray (16 inserts) with the insert tip at about
220 C. Stop when the insert is flush with the boss top.

### 3. Glue a pixel under every halo

Turn a halo upside down. Put a dab of hot glue next to the square recess and press a pixel board on with its LED in
the recess and its pads facing you. Solder three 26 AWG wires (5 V, GND, data) per pixel later in chain order
(step 8), so leave the pads free of glue.

### 4. Fit halos and buttons into the tiles

Drop a halo into each of the 16 tile bores (top face up, flush with the tile). Push a button through the halo from
the top until its clips snap under the halo rim; the button now holds the halo. Crimp a 2.8 mm terminal on two
wires for each button.

### 5. Build the level board

If your ESP32-S3 board came with loose header strips, solder them on first, pins down.

Solder the DIP-14 socket, the 330 ohm resistor, the two 10k resistors, the two 100 nF capacitors and header pins on
the 2 x 8 cm board as in the wiring diagram (`docs/wiring.svg`): 74AHCT125 pins 1, 4, 7, 10, 12 to GND, pin 13 and
14 to 5 V, inputs 2/5/9 from GPIO2/39/40, outputs 3 (through 330 ohm) to the first pixel, 6 and 8 to the display.

### 6. Fit the power tray

The power tray has the USB slot, the DC jack hole, the rocker cut-out, the display window and the menu button
hole. Fit the DC jack and the menu button with their nuts, snap the rocker in, screw the display to its four posts
(M2 x 6) with the digits in the window, screw the level board to its posts (M2 x 6), set the two lever connectors and
the capacitor into their frames, stick the buzzer module into its frame and slide the ESP32 into its cradle with the
USB ports at the slot.

![Power tray](renders/detail-power-tray.png)

### 7. Join the trays

Stand the four trays side by side (power tray front-left). Bolt each shared wall with two M3 x 10 screws and nuts
(8 in total); the cable windows line up.

### 8. Wire it

Pin map (single source `cad/wiring.py`):

| GPIO | Goes to |
|---|---|
| GPIO1 | Board divider mid-point of 10k / 10k from the 5 V rail |
| GPIO2 | 74AHCT125 pin 2 (1A); 1Y pin 3 -> 330 ohm -> pixel 00 DIN |
| GPIO39 | 74AHCT125 pin 5 (2A); 2Y pin 6 -> display CLK |
| GPIO40 | 74AHCT125 pin 9 (3A); 3Y pin 8 -> display DIO |
| GPIO41 | Piezo buzzer module S pin |
| GPIO42 | Menu button one terminal (other terminal to GND) |
| GPIO4 | Arcade button 00 terminal A (other terminal to the button ground chain) |
| GPIO5 | Arcade button 01 terminal A (other terminal to the button ground chain) |
| GPIO6 | Arcade button 02 terminal A (other terminal to the button ground chain) |
| GPIO7 | Arcade button 03 terminal A (other terminal to the button ground chain) |
| GPIO15 | Arcade button 10 terminal A (other terminal to the button ground chain) |
| GPIO16 | Arcade button 11 terminal A (other terminal to the button ground chain) |
| GPIO17 | Arcade button 12 terminal A (other terminal to the button ground chain) |
| GPIO18 | Arcade button 13 terminal A (other terminal to the button ground chain) |
| GPIO8 | Arcade button 20 terminal A (other terminal to the button ground chain) |
| GPIO9 | Arcade button 21 terminal A (other terminal to the button ground chain) |
| GPIO10 | Arcade button 22 terminal A (other terminal to the button ground chain) |
| GPIO11 | Arcade button 23 terminal A (other terminal to the button ground chain) |
| GPIO12 | Arcade button 30 terminal A (other terminal to the button ground chain) |
| GPIO13 | Arcade button 31 terminal A (other terminal to the button ground chain) |
| GPIO14 | Arcade button 32 terminal A (other terminal to the button ground chain) |
| GPIO21 | Arcade button 33 terminal A (other terminal to the button ground chain) |

- Buttons: terminal A to its GPIO; all terminal B joined by one ground wire to an ESP32 GND pin.
- Button lead to a header pin: cut an F-F Dupont jumper, solder the 26 AWG lead to the cut end, cover with
  heat-shrink and plug the socket end onto the GPIO pin.
- Pixels: chain 00 01 02 03 13 12 11 10 20 21 22 23 33 32 31 30 (row, column), DOUT to the next DIN; 5 V and GND
  daisy-chained in 22 AWG from the levers to pixel 00 and on. Leave 100 mm slack through each cable window.
- Power: jack + -> rocker -> 5 V lever; jack - -> GND lever. Each lever takes exactly five wires (see diagram).
  The ESP32 gets 5 V only through the 1N5819 (band towards the ESP32).

![Wiring diagram (also in this repository as docs/wiring.svg).](docs/wiring.png)

### 9. Close the tiles

Lay each tile on its tray (the four corner bosses locate it) and screw it down with four M3 x 8 screws.

![Exploded view](renders/exploded.png)

### 10. First power-on

With the ESP32 unplugged from the board's 5 V, switch on and measure 4.9-5.3 V across the lever connectors. Then
connect everything and switch on: the halos stay dark until the firmware sees the 5 V rail.

### 11. Flashing and first start

The firmware is in the `firmware/` folder of this repository. It needs only the Espressif
Arduino core; the LED and display drivers are part of the sketch.

#### 11.1 Flash the ESP32-S3

Plug the USB-C data cable into the port marked **USB**; use it for flashing and for the console. The 5 V adapter may be on or off: the 1N5819 keeps
USB power away from the LEDs, and with the adapter off the firmware never drives the LEDs or the display.

1. Arduino IDE: add `https://espressif.github.io/arduino-esp32/package_esp32_index.json` under Preferences >
   Additional boards manager URLs and install **esp32 by Espressif Systems 3.3.13**.
2. Open `firmware/led_button_game_table/led_button_game_table.ino`, choose Tools > Board > esp32 > **ESP32S3 Dev
   Module** and set Tools > **USB CDC On Boot > Enabled**. Keep the other settings and press Upload.
3. With arduino-cli instead: `arduino-cli compile --fqbn esp32:esp32:esp32s3:CDCOnBoot=cdc
   firmware/led_button_game_table`, then the same with `upload -p <port>`.
4. If the upload does not start: hold BOOT, tap RESET, release BOOT, upload again, then tap RESET.

#### 11.2 First start on the console

Open the serial monitor on the USB port at 115200 baud with newline line endings and type `help`.

1. Adapter off: the console prints `no 5 V rail` once and the table stays dark.
2. Adapter on: `5 V rail ok`, the first five halos light in their game colours and the display shows `GAME`.
3. `test leds`: each pixel lights red, green and blue in chain order (00 01 02 03 13 12 11 10 20 21 22 23 33 32 31
   30, row then column). If the chain stops at one halo, check that pixel's DOUT and the next pixel's DIN.
4. `test buttons`: press all 16 buttons. Each press prints its cell (`button cell 6 (row 1, column 2)`) and lights
   it white. A button that prints the wrong cell is on the wrong GPIO (step 8 table). The menu button ends the test.
5. `test display` shows `88:88`, then an 8 on each digit in turn. If the display stays dark, check CLK and DIO
   through the 74AHCT125 (pins 5/6 and 9/8).
6. `test buzzer` plays three tones (200, 1000 and 4000 Hz).
7. Optional phone page: `wifi <password>` (8-63 characters, no spaces) starts the access point `LED-Game-XXXX`.
   Join it and open http://192.168.4.1/ for game buttons, scores, brightness and sound. `wifi off` switches it off.
   There is no default password, and the password is never printed.

#### 11.3 Settings and safety defaults

Brightness starts at 50 % and sound on. Hold the menu button 3 s for settings: cells 0-3 set 25/50/75/100 %, cell 4
sound off, cell 5 sound on, hold cell 7 for 3 s to reset the high scores, then press the menu button to save. The
firmware caps the LED current estimate at 1500 mA (16 pixels at full white are about 960 mA). When the adapter is
switched off mid-game the game pauses and the LEDs go dark; it continues when the adapter is back on.

### 12. The games

Menu: the first five cells glow in game colours (red whack-a-mole, blue memory, orange reaction duel, white lights
out, green tug of war). Press one to start; the display counts 3-2-1. Player 1 sits on the display side and owns rows
0-1 in the two-player games; player 2 owns rows 2-3.

- **Whack-a-mole** (30 s): hit the lit button. The light gets shorter after every hit. A wrong button costs a point.
- **Memory**: watch the growing sequence and repeat it, 5 s per press. The score is the longest sequence repeated.
- **Reaction duel**: wait for your light and press it first. Pressing before the light gives the point to the other
  player. First to 5.
- **Lights out**: a button toggles itself and its four neighbours. Switch all of them off.
- **Tug of war** (60 s): hit your own lit target as often as you can. A lead of 8 wins at once.

The menu button returns to the menu (the running game's score is not saved). After 60 s in the menu an animation
runs, and after 10 minutes the table goes dark until a button is pressed.

## Bill of Material and build guide (PDF)

- **Bill of Material (web page):** [open in the browser](https://toolknox.github.io/hawkridge-led-button-game-table/bill-of-material.html) - click straight through to each part.
- More Hawkridge builds: [browse every project with its parts list](https://toolknox.github.io/?utm_source=github&utm_medium=readme&utm_campaign=led-button-game-table)
- [Bill of Material (PDF)](docs/LED%20Button%20Game%20Table%20-%2016%20Lit%20Arcade%20Buttons%2C%20Five%20Games%20-%20Bill%20of%20Material.pdf) - every part to buy, with shop links.
- [Build Guide (PDF)](docs/LED%20Button%20Game%20Table%20-%2016%20Lit%20Arcade%20Buttons%2C%20Five%20Games%20-%20Build%20Guide.pdf)

## Repository contents

- `firmware/` - Hawkridge's own ESP32-S3 firmware (MIT, `firmware/LICENSE`): the sketch `led_button_game_table/` (`led_button_game_table.ino`, `config.h` with the settings, `pins.h` with the pin map, `game_logic.h` with the button debouncer, the five games, the LED current limiter, the pixel chain, the display and pixel output, rail sense, serial console and web API, `web_page.h` with the phone page), host unit tests, a mutation check and a host build of the web API with `serve_page.py` in `host-tests/`, a Wokwi simulation in `wokwi/` and a README with every command.
- `print-files/` - the 4 print files (STL, 24 prints): the top tile (printed four times), the tray (three times), the power tray and the halo ring (sixteen times).
- `cad/` - CadQuery source of every part and the assembly (`params.py` holds every dimension), the geometry check in `checks/`, and the exported STL and STEP files in `out/`.
- `renders/` - CAD renders of the table, the exploded modules, a halo section, the power tray and the front panel.
- `docs/` - this build guide as Markdown and PDF, the Bill of Material PDF, the wiring diagram (SVG and PNG), the firmware specification, the design rules, the sources for bought-part dimensions and the list of risks only a real build can show.
- `.github/workflows/firmware.yml` - the firmware check (host tests, sanitizer run, mutation check, web API host build and ESP32-S3 compile).

## Licence

Designed by Hawkridge. Printed parts, CAD, STL/STEP files, renders and documents: Creative Commons Attribution-NonCommercial-ShareAlike 4.0 International (CC BY-NC-SA 4.0), see `LICENSE.md`. Firmware in `firmware/`: MIT licence (`firmware/LICENSE`).
