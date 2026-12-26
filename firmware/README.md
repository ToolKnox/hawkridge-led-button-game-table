# LED button game table firmware

Firmware for the Hawkridge LED button game table: ESP32-S3-DevKitC-1, 16 arcade buttons in a 4 x 4 grid, one WS2812B
pixel under each button's halo ring, a TM1637 4-digit score display, a piezo buzzer, a menu button and a 10k/10k divider
that reads the 5 V rail. Five games: whack-a-mole, memory, reaction duel (2 players), lights out and tug of war
(2 players). The board can also run its own Wi-Fi access point with a page for starting games, scores and settings (no
internet, cloud or app). Written by Hawkridge from `docs/firmware-spec.md`. Only the Espressif Arduino core is needed
(own WS2812B and TM1637 drivers, no extra libraries). MIT licence (`LICENSE`).

The firmware is compile- and unit-tested and simulated; it has not yet run on a built table.

## Files

| Path | What it is |
|---|---|
| `led_button_game_table/led_button_game_table.ino` | pins, ADC, RMT (WS2812B), TM1637 bit-bang, buzzer (LEDC), NVS, Wi-Fi access point and web server; maps inputs and outputs only |
| `led_button_game_table/game_logic.h` | all behaviour: debouncer, rail sense, the five games, menu, settings, tests, LED frame (brightness, current cap, chain order), TM1637 bit sequence, WS2812B symbols, console and web API |
| `led_button_game_table/web_page.h` | the page served at http://192.168.4.1/ (one HTML file, no internet needed) |
| `led_button_game_table/config.h` | every constant (timings, limits, game rules) |
| `led_button_game_table/pins.h` | ESP32-S3 pin map (same as `docs/wiring.svg`) |
| `host-tests/` | native unit tests (`make -C firmware/host-tests`), `mutate.sh`, and `serve_page.py` + `api_server.cpp` to try the page on a computer |
| `wokwi/` | Wokwi simulation (`diagram.json`, `wokwi.toml`) |
| `.github/workflows/firmware.yml` | CI: host tests, sanitizers, mutation check, compile for the ESP32-S3 |

## Build and flash

Flash and use the console through the USB-C port marked **USB** (the ESP32-S3's own USB; 115200 baud, newline). The
sketch needs **USB CDC On Boot: Enabled**, otherwise the console is silent on that port. The 5 V adapter can stay on or
off while flashing: the 1N5819 diode keeps USB power off the LED rail, and with the adapter off the LEDs and the display
are never driven.

```
arduino-cli config add board_manager.additional_urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core update-index
arduino-cli core install esp32:esp32@3.3.13
arduino-cli compile --fqbn esp32:esp32:esp32s3:CDCOnBoot=cdc firmware/led_button_game_table
arduino-cli upload -p <port> --fqbn esp32:esp32:esp32s3:CDCOnBoot=cdc firmware/led_button_game_table
```

Arduino IDE: add the URL above under Preferences > Additional boards manager URLs, install "esp32 by Espressif
Systems" 3.3.13, open `led_button_game_table/led_button_game_table.ino`, choose Tools > Board > esp32 > "ESP32S3 Dev
Module", set Tools > USB CDC On Boot > **Enabled**, keep the other defaults and upload. If the upload does not start,
hold BOOT, tap RESET, release BOOT, upload again, then tap RESET.

## First start

Open a serial monitor on the USB port (115200 baud, newline) and type `help`.

1. With the adapter off you see `no 5 V rail`: the LEDs and the display stay dark and games cannot start.
2. Switch the adapter on: `5 V rail ok`, the first five halos light in their game colours and the display shows
   `GAME`.
3. `test leds` lights each pixel red, green, blue in chain order (00 01 02 03 13 12 11 10 20 21 22 23 33 32 31 30).
   A pixel that stays dark or shows the wrong colour points at its solder joints or the chain order.
4. `test buttons` prints the cell of every press (`button cell 6 (row 1, column 2)`) and lights it white. Press all 16;
   the menu button or `stop` ends the test.
5. `test display` shows `88:88`, then an 8 on each digit in turn. `test buzzer` plays 200, 1000 and 4000 Hz.
6. Optional Wi-Fi: `wifi <password>` (8-63 characters, no spaces) starts the access point `LED-Game-XXXX`; open
   http://192.168.4.1/ on a phone joined to it. `wifi off` stops it. There is no default password.

## Playing

The menu lights cells 0-4 (the row nearest player 1, plus the first cell of row 1): red whack-a-mole, blue memory,
orange reaction duel, white lights out, green tug of war. Press one to start: 3-2-1 on the display, then go.

- **Whack-a-mole** (30 s): hit the lit button. +1 per hit, -1 for a wrong button (never below 0). The light stays
  1200 ms at first and 4 % shorter after every hit, down to 350 ms. Display: seconds left, then the score.
- **Memory**: watch the sequence, repeat it. One cell longer each round, a bit faster each round. 5 s per press;
  a wrong press ends the game. Display: the current length; the score is the longest sequence you repeated (max 64).
- **Reaction duel** (2 players, player 1 owns rows 0-1, player 2 rows 2-3): wait in the dark (1.5-5 s), then one
  button lights in each half. First to press theirs wins the round; pressing in your half before the light gives the
  point to the other player. First to 5. Display: `P1:P2`.
- **Lights out**: a button toggles itself and its four neighbours. Switch them all off. Each level starts from a
  solvable pattern. Display: moves.
- **Tug of war** (2 players, 60 s): each player hits their own lit target; it jumps after every hit. Lead by 8 to win
  at once, else the leader at 60 s wins. Display: the leading player and the lead (`1  3`). The leading half pulses at
  a lead of 4 or more.

The menu button returns to the menu (a running game is dropped, its score not saved). Hold it 3 s for settings:
cells 0-3 = brightness 25/50/75/100 %, cell 4 = sound off, cell 5 = sound on, hold cell 7 for 3 s = reset the high
scores; press the menu button to save. After 60 s in the menu an animation runs; after 10 min everything goes dark
until a button is pressed (that press only wakes the table).

## Console

`help`, `state`, `test leds|buttons|display|buzzer`, `game <1-5>`, `stop`, `bright <25|50|75|100>`, `sound on|off`,
`wifi <password>|off`, `scores`, `reset scores`. Lines longer than 96 characters are refused. The Wi-Fi password is
never printed.

## Web page and API

`GET /api/state` (JSON: mode, game, score, p1, p2, left_s, level, rail, rail_mv, bright, sound, wifi, hs[5]),
`POST /api/start?game=1..5`, `POST /api/stop`, `POST /api/set?bright=25|50|75|100&sound=0|1`. Starts are refused
while the 5 V rail is off. The page cannot set the Wi-Fi password.

## Safe defaults

- The first lines of `setup()` drive the LED data pin, both display lines and the buzzer pin LOW, then switch on the
  button pull-ups.
- Nothing is sent to the LEDs or the display until the 5 V rail reads >= 4.4 V (median of 5 samples, every 50 ms).
  Below 4.2 V the pins are held LOW again (the 74AHCT125 is unpowered then), games pause and the buzzer stops. When the
  rail returns, an all-off frame and a blank display go out first.
- LED current: brightness setting first (default 50 %), then every channel is scaled so the estimate (20 mA per colour
  at full) stays <= 1500 mA. 16 pixels at full white are 960 mA.
- LED frames only on change and at most 100 Hz; display frames at most 20 Hz; the loop never blocks for more than
  about 5 ms. Task watchdog 2 s.
- The access point is off until you set a password. NVS is written only after a settings change, a new high score or
  `wifi`.

## Tests and simulation

```
make -C firmware/host-tests                 # native unit tests
bash firmware/host-tests/mutate.sh          # every seeded bug must fail the tests
python3 firmware/host-tests/serve_page.py   # the page on http://127.0.0.1:8080/ with a host build of the API
```

`serve_page.py` also offers test paths: `POST /host/rail?mv=3000` (switch the simulated rail off), `/host/speed?x=20`,
`/host/press?cell=5` and `GET /host/leds` (the 16 cell colours).

Wokwi: compile with `--output-dir firmware/build`, then open `firmware/wokwi/` in Wokwi for VS Code. The diagram has
the board, 16 push buttons, 16 chained NeoPixels in the table's chain order, a TM1637 display, a buzzer, the menu
button and a potentiometer standing in for the rail divider (776 = 5.0 V; turn it down to see `no 5 V rail`). Wokwi has
no 74AHCT125 (direct wires), no halo optics and no access point (the page is tested with `serve_page.py`).
