# Firmware specification: LED button game table

Written by Hawkridge before the firmware; `firmware/` was written from this file only. Our own design; no code from any comparable build.

## Board and toolchain

- Board: ESP32-S3-DevKitC-1 (N8R8 or N16R8 module), FQBN `esp32:esp32:esp32s3`, Arduino-ESP32 core 3.3.13 (persistent
  toolchain, skill pitfall 88), USB CDC on boot enabled, console 115200 baud on the USB-C "USB" port.
- Libraries: none outside the core. Own RMT-based WS2812B driver, own write-only TM1637 driver, core `WebServer`,
  `Preferences`, `WiFi`. Licence MIT.
- Project: `firmware/led_button_game_table/` (`.ino` + hardware-free `game_logic.h` shared with `host-tests/`),
  `.github/workflows/firmware.yml` compiles it, `firmware/wokwi/diagram.json` + `wokwi.toml`.

## Pin map (single source: `cad/wiring.py`, checked against this table)

| GPIO | Signal | Direction | Connection |
|---|---|---|---|
| GPIO1 | `VSENSE` | analog in | Board divider: mid-point of 10k / 10k from the 5 V rail |
| GPIO2 | `LED_DATA` | output | 74AHCT125: pin 2 (1A); 1Y pin 3 -> 330 ohm -> pixel 00 DIN |
| GPIO39 | `TM_CLK` | output | 74AHCT125: pin 5 (2A); 2Y pin 6 -> display CLK |
| GPIO40 | `TM_DIO` | output | 74AHCT125: pin 9 (3A); 3Y pin 8 -> display DIO |
| GPIO41 | `BUZZER` | output (LEDC) | Piezo buzzer module: S pin |
| GPIO42 | `MENU` | input, pull-up | Menu button: one terminal (other terminal to GND) |
| GPIO4 | `BTN_00` | input, pull-up | Arcade button 00: terminal A (other terminal to the button ground chain) |
| GPIO5 | `BTN_01` | input, pull-up | Arcade button 01: terminal A (other terminal to the button ground chain) |
| GPIO6 | `BTN_02` | input, pull-up | Arcade button 02: terminal A (other terminal to the button ground chain) |
| GPIO7 | `BTN_03` | input, pull-up | Arcade button 03: terminal A (other terminal to the button ground chain) |
| GPIO15 | `BTN_10` | input, pull-up | Arcade button 10: terminal A (other terminal to the button ground chain) |
| GPIO16 | `BTN_11` | input, pull-up | Arcade button 11: terminal A (other terminal to the button ground chain) |
| GPIO17 | `BTN_12` | input, pull-up | Arcade button 12: terminal A (other terminal to the button ground chain) |
| GPIO18 | `BTN_13` | input, pull-up | Arcade button 13: terminal A (other terminal to the button ground chain) |
| GPIO8 | `BTN_20` | input, pull-up | Arcade button 20: terminal A (other terminal to the button ground chain) |
| GPIO9 | `BTN_21` | input, pull-up | Arcade button 21: terminal A (other terminal to the button ground chain) |
| GPIO10 | `BTN_22` | input, pull-up | Arcade button 22: terminal A (other terminal to the button ground chain) |
| GPIO11 | `BTN_23` | input, pull-up | Arcade button 23: terminal A (other terminal to the button ground chain) |
| GPIO12 | `BTN_30` | input, pull-up | Arcade button 30: terminal A (other terminal to the button ground chain) |
| GPIO13 | `BTN_31` | input, pull-up | Arcade button 31: terminal A (other terminal to the button ground chain) |
| GPIO14 | `BTN_32` | input, pull-up | Arcade button 32: terminal A (other terminal to the button ground chain) |
| GPIO21 | `BTN_33` | input, pull-up | Arcade button 33: terminal A (other terminal to the button ground chain) |

Avoided: GPIO0/3/45/46 (straps), 19/20 (USB), 43/44 (UART0), 26-37 (flash and octal PSRAM), 38/48 (RGB LED).
Grid cell (r, c): r = 0 is the row nearest player 1 (display side), c = 0 is player 1's left. Cell index = 4 r + c.
Pixel chain (chain position k -> cell index): CHAIN = {0, 1, 2, 3, 7, 6, 5, 4, 8, 9, 10, 11, 15, 14, 13, 12}

## Safe defaults and power

1. Boot order: before anything else drive GPIO2, GPIO39 and GPIO40 LOW as outputs; buzzer pin LOW; then buttons
   INPUT_PULLUP. No LED data is sent until the rail is confirmed.
2. `VSENSE`: ADC with 11 dB attenuation, rail = 2 x pin voltage (10k/10k). Rail OK at >= 4400 mV, lost below 4200 mV
   (hysteresis), sampled every 50 ms, median of 5. While the rail is not OK (USB only, switch off): LEDs and display
   are never driven (pins held LOW, so the unpowered 74AHCT125 sees no input), games pause, console prints
   `no 5 V rail` once. On rail OK: send all-off to the 16 pixels, blank the display, show the menu.
3. LED current limit: estimated current = sum over pixels of (R + G + B) / 255 x 20 mA (S38: about 20 mA per colour
   at full); if above `LED_MAX_MA` = 1500 mA, scale every channel by the same factor. Global brightness setting
   25 / 50 / 75 / 100 % applied first (default 50 %). Full white on all 16 pixels unscaled would be 960 mA, so the cap
   matters only if the pixel count is raised; keep it.
4. Task watchdog on; the main loop ticks every 1 ms and must not block longer than 10 ms. LED frames are sent only on
   change, at most 100 Hz; display frames at most 20 Hz.

## Drivers

- WS2812B (S37): GRB order, 800 kHz, T0H 0.4 us, T1H 0.8 us (+-150 ns), bit period 1.25 us, reset low >= 80 us
  (datasheet minimum 50 us), via the core's RMT API. 16 pixels, chain order CHAIN.
- TM1637 (S40), write-only through the 74AHCT125 (a one-way buffer): start, byte LSB first, ninth (ACK) clock with
  DIO driven LOW by us and never read, stop. Bit half-period 20 us. Commands 0x40 (auto address), 0xC0 + 4 digit
  bytes, 0x88 | brightness 0-7. Font: 0-9, A b C d E F, H, L, P, r, t, U, n, o, -, blank, colon on digit 1.
- Buttons: each input sampled every 1 ms; a state change is accepted after 10 consecutive equal samples. Events:
  `press`, `release`, `held` (still pressed by the raw level after 1000 ms; a tap whose release is being debounced
  never becomes `held`). Pressed = LOW.
- Menu button: same debouncer; short press = back to the menu (aborts a game, score not saved); hold 3 s = settings.
- Buzzer (piezo module, S pin): LEDC square wave 50 % duty, tones 200-4000 Hz; sound off = never driven.

## Games (all host-tested with injected time and a seeded random source)

Menu: cells 0-4 glow in their game colours (cell 0 whack-a-mole red, 1 memory blue, 2 duel orange, 3 lights-out
white, 4 tug of war green); the display shows `GAME`. Pressing a game cell starts a 3-2-1 countdown (display + beeps).
After 60 s idle the menu runs an attract animation; after 10 min idle the LEDs and display go dark until any button.

1. **Whack-a-mole** (1 player, 30 s): one random cell lights (never the same cell twice in a row) for a window that
   starts at 1200 ms and shrinks 4 % per hit to at least 350 ms. Hit = +1, a wrong cell = -1 (score never below 0),
   timeout = 0. The display shows the seconds left, then the score. High score in NVS.
2. **Memory** (1 player): the table shows a growing random sequence of cells (on 500 ms, gap 150 ms, 5 % faster per
   level, at least 250 ms on); the player repeats it. 5 s timeout per press, a wrong press ends the game. Score =
   longest correct sequence, maximum 64. High score in NVS.
3. **Reaction duel** (2 players): player 1 owns rows 0-1, player 2 rows 2-3. All dark for a random 1.5-5 s, then one
   cell lights in each half at mirrored positions (player 2's cell = player 1's cell turned 180 degrees). The first to
   press their lit cell wins the round. Pressing a cell in your own half before the light = false start, point to the
   other player. Both presses in the same 1 ms tick: round replayed. First to 5 points. The display shows `P1:P2`.
4. **Lights out** (1 player): pressing a cell toggles it and its up/down/left/right neighbours. A level starts from
   all-off with (level + 3) distinct random presses applied (so every start is solvable) and is never already
   solved. All off = solved, next level. The display shows the move count.
5. **Tug of war** (2 players, 60 s): each player has one lit target cell in their half, moved to a new random cell
   after every hit. Lead = player-1 hits minus player-2 hits; the first to lead by 8 wins, otherwise the leader at
   60 s (tie = draw). The display shows the lead; at a lead of 4 or more the leading half pulses.

## Settings (menu hold 3 s)

Row 0 cells = brightness 25 / 50 / 75 / 100 %; cell 4 = sound off, cell 5 = sound on; cell 7 held 3 s = reset high
scores. Short menu press saves to NVS and returns. NVS namespace `ledgame`: `bright`, `sound`, `hs1`..`hs5`, `wifipw`.

## Wi-Fi page (served by the board, no cloud)

SoftAP `LED-Game-XXXX` (last two MAC bytes), WPA2. The AP stays off until the builder sets a password over the console
at first start (`wifi <password>`, 8-63 characters, stored in NVS; `wifi off` clears it). No default password in the
repository. Page at 192.168.4.1: current game and score, high scores, start buttons for the five games, stop,
brightness, sound. API: `GET /api/state` (JSON), `POST /api/start?game=1..5`, `POST /api/stop`,
`POST /api/set?bright=25|50|75|100&sound=0|1`. Starts are refused while the rail is not OK.

## Console (USB CDC, 115200)

`help`, `state`, `test leds` (each pixel red, green, blue in chain order), `test buttons` (prints the cell of every
press), `test display` (8888 then each digit), `test buzzer`, `game <1-5>`, `stop`, `bright <25|50|75|100>`,
`sound on|off`, `wifi <password>|off`, `scores`, `reset scores`.

## Host tests (native, no board) must cover

Debouncer (bounce, held only while raw pressed), the five game state machines (time and random injected), Lights Out
toggle rule, start solvable and never solved, memory timeouts and maximum length, duel false start and same-tick
replay, whack-a-mole window shrink and floor, tug win and time limit, current limiter scaling, CHAIN is a bijection
of the 16 cells, TM1637 bit sequence (font bytes, ACK clock with DIO LOW), VSENSE hysteresis, console and API
parsers, settings ranges, safe boot order (pins LOW before any other init).

## Wokwi

`esp32-s3-devkitc-1`, 16 `wokwi-pushbutton`, 16 chained `wokwi-neopixel`, `wokwi-tm1637-7segment`, `wokwi-buzzer`,
a `wokwi-potentiometer` on GPIO1 for VSENSE. Not in Wokwi: the 74AHCT125 (simulated with direct wires), the halo
optics, the SoftAP page (test it with a host build of the API, O4 pattern).

## Implementation decisions

The pin map is unchanged. Decisions where the spec left room:

1. Compile with `--fqbn esp32:esp32:esp32s3:CDCOnBoot=cdc` (the spec's "USB CDC on boot enabled"); the workflow and
   the guide use the same option. `Serial.setTxTimeoutMs(0)` so the loop never waits for an absent USB host.
2. WS2812B on the RMT at 20 MHz: T0H 8 / T0L 17 / T1H 16 / T1L 9 ticks (0.40 / 0.85 / 0.80 / 0.45 us) and an 80 us
   low reset symbol, 2 RMT memory blocks. When the rail is lost the RMT channel is released and GPIO2 is held LOW.
3. TM1637: every step changes one line and lasts 20 us (about 200 steps, about 4 ms per frame). Lines idle HIGH while
   the rail is OK, LOW while it is lost. Brightness 25/50/75/100 % maps to TM1637 levels 1/3/5/7; sleep sends the
   display-off command 0x80. Font additions so `GAME` can be shown: G = 0x3D, M = 0x37 (upside-down U), S = 5.
4. Countdown: 800 Hz 120 ms beeps on 3, 2 and 1, then 1600 Hz 300 ms on go; LEDs dark.
5. Rail: first decision after 5 samples (about 200 ms after boot); `no 5 V rail` is printed once per loss. A game
   paused by a rail loss continues when the rail returns (the game clock stops while it is off; presses are ignored).
   "Show the menu" applies at boot.
6. Result screen: presses are ignored for 1 s, then any button or 15 s returns to the menu. Two-player games pulse the
   winner's half.
7. Idle: the attract animation is a rainbow along the chain. The first press in attract or sleep only wakes the menu.
8. Whack-a-mole: a wrong press does not move the mole; a timeout moves it and keeps the window.
9. Memory: the 150 ms gap stays fixed; on time 500 x 0.95^(n-1) ms, at least 250 ms; 600 ms pause before each
   sequence; cells may repeat; presses while the sequence is shown are ignored; the 5 s timeout counts from the end of
   the sequence or the last correct press; tone 400 + 100 x cell Hz.
10. Reaction duel: a press in the same tick as the light is a false start; a press on another cell of your own half
    after the light is ignored; both false starts in the same tick replay the round. Round end shows the point
    winner's half for 1 s.
11. Lights out: the level counter is the score; each solved level is saved at once (a menu abort only drops the
    unsolved level); the next level starts 1 s after a solve; from level 13 all 16 cells are pressed.
12. Tug of war: presses on dark cells are ignored; the pulse is a 0-25 % triangle over 800 ms on the leading half.
13. High scores: `hs1` whack-a-mole hits, `hs2` memory length, `hs3` best duel reaction ms (lower is better, 0 =
    none), `hs4` lights-out level, `hs5` most tug-of-war hits by one player. NVS types: `bright`/`sound` UChar,
    `hs1`..`hs5` ULong, `wifipw` String. Default sound on. Loaded values are range-checked (bad ones fall back).
14. Settings apply live and are saved by the menu press; console and web changes are saved at once. Cell 7 pulses
    while it is held.
15. Wi-Fi password: printable ASCII without spaces (the console splits at spaces). The web API cannot set it. No page
    token (one table, one page).
16. Tests: `test leds` 300 ms per colour (14.4 s); `test display` 1 s for 88:88 then 500 ms per digit; `test buzzer`
    is refused while the sound is off; `test buttons` works without the rail (prints only) and ends after 30 s idle,
    on the menu button or on `stop`. Console lines up to 96 characters.
17. Task watchdog 2 s. NVS is written only after a settings change, a new high score or `wifi`.
