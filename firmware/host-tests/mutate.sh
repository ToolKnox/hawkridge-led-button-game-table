#!/bin/bash
# Mutation check for game_logic.h: each mutant changes one rule with sed; the host tests must fail for every one.
# Usage: host-tests/mutate.sh [workdir]   (default: ${TMPDIR:-/tmp}/lbg-mut; nothing is written next to the sources)
# Copyright (c) 2026 Hawkridge. MIT licence, see firmware/LICENSE.
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
SRC=$HERE/../led_button_game_table
W=${1:-${TMPDIR:-/tmp}/lbg-mut}
mkdir -p "$W"
cp "$SRC/config.h" "$SRC/pins.h" "$W/"

esc() { printf '%s' "$1" | sed -e 's/[]\/$*.^[]/\\&/g'; }
escr() { printf '%s' "$1" | sed -e 's/[\/&]/\\&/g'; }

killed=0
total=0
mut() {  # name, exact one-line text, replacement
  local name=$1 a=$2 b=$3 n
  total=$((total + 1))
  n=$(grep -cF -- "$a" "$SRC/game_logic.h")
  if [ "$n" != 1 ]; then
    echo "$name: PATTERN FOUND $n TIMES (script error)"
    return
  fi
  sed -e "s/$(esc "$a")/$(escr "$b")/" "$SRC/game_logic.h" > "$W/game_logic.h"
  if cmp -s "$SRC/game_logic.h" "$W/game_logic.h"; then
    echo "$name: NOT APPLIED (script error)"
    return
  fi
  if ! g++ -std=c++11 -O1 -I"$W" -o "$W/t" "$HERE/test_game_logic.cpp" 2> "$W/cc.log"; then
    echo "$name: killed (does not compile)"
    killed=$((killed + 1))
    return
  fi
  local res last
  res=$(timeout 60 "$W/t" 2>&1)
  local rc=$?
  last=$(printf '%s\n' "$res" | tail -1)
  if [ $rc -ne 0 ]; then
    echo "$name: killed ($last)"
    killed=$((killed + 1))
  else
    echo "$name: SURVIVED ($last)"
  fi
}

# drivers and safety
mut "debounce 5 samples" "if (++count >= DEBOUNCE_N) {" "if (++count >= DEBOUNCE_N / 2) {"
mut "held without raw level" "if (stable && raw && !heldDone && now - since >= HELD_MS) {" "if (stable && !heldDone && now - since >= HELD_MS) {"
mut "rail max not median" "uint32_t r = 2u * s[2];" "uint32_t r = 2u * s[4];"
mut "rail no hysteresis" "if (ok && mv < RAIL_LOST_MV) {" "if (ok && mv < RAIL_OK_MV) {"
mut "rail sampled every 1 ms" "next = now + RAIL_SAMPLE_MS;" "next = now + 1;"
mut "rail message repeated" "if (!rail_.ok && !noRailSaid_ && rail_.n >= 5) {" "if (!rail_.ok && rail_.n >= 5) {"
mut "frames sent without rail" "if (!rail_.ok) {  // pins held LOW" "if (false) {  // pins held LOW"
mut "game clock runs without rail" "      out_.railOk = false;" "      out_.railOk = false; gt_ += dt;"
mut "no all-off frame on rail return" "memset(out_.leds, 0, sizeof(out_.leds));" "(void)0;"
mut "start without rail" 'if (!rail_.ok) return setReply("ERR no 5 V rail (switch on the adapter)");  // no start without the LEDs' "if (false) return reply_;  // no start without the LEDs"
mut "boot: pull-ups first" "  h.outLow(PIN_LED_DATA);" "  h.inPullup(PIN_MENU); h.outLow(PIN_LED_DATA);"
mut "tm1637 MSB first" "setDio((uint8_t)((b >> i) & 1));" "setDio((uint8_t)((b >> (7 - i)) & 1));"
mut "tm1637 no ACK clock" "    setClk(0);  // ninth (ACK) clock" "    return;  // ninth (ACK) clock"
mut "tm1637 ACK DIO high" "setDio(0);  // ACK slot: DIO LOW" "setDio(1);  // ACK slot: DIO LOW"
mut "tm1637 brightness cmd 0x80" "byte(on ? (uint8_t)(0x88 | (bright & 7)) : (uint8_t)0x80);" "byte(on ? (uint8_t)(0x80 | (bright & 7)) : (uint8_t)0x80);"
mut "tm1637 fixed address cmd" "b.byte(0x40);" "b.byte(0x44);"
mut "tm brightness map" "return (uint8_t)(bright_ / 25 * 2 - 1);" "return (uint8_t)(bright_ / 25 * 2 - 2);"
mut "ws2812 LSB first" "for (int b = 7; b >= 0; b--) {" "for (int b = 0; b < 8; b++) {"
mut "ws2812 short reset" "out[k].d0 = WS_RESET_TICKS / 2;" "out[k].d0 = 10;"
mut "ws2812 RGB not GRB" "out[3 * k] = c[1];" "out[3 * k] = c[0];"
mut "chain order ignored" "const uint8_t* c = cells[CHAIN[k]];" "const uint8_t* c = cells[k];"
mut "current cap at 2x" "if (est <= maxMa) return;" "if (est <= maxMa * 2) return;"
mut "brightness ignored" "px[i][c] = (uint8_t)((uint32_t)px[i][c] * pct / 100u);" "px[i][c] = (uint8_t)((uint32_t)px[i][c] * 100u / 100u);"
mut "led frames every tick" "if (memcmp(frame, sentLeds_, sizeof(frame)) && now - ledAt_ >= LED_MIN_GAP_MS) {" "if (memcmp(frame, sentLeds_, sizeof(frame)) && now - ledAt_ >= 1) {"
mut "display at 100 Hz" "now - dispAt_ >= DISP_MIN_GAP_MS" "now - dispAt_ >= 10"
mut "millis compare not wrap safe" "inline bool reached(uint32_t now, uint32_t t) { return (int32_t)(now - t) >= 0; }" "inline bool reached(uint32_t now, uint32_t t) { return now >= t; }"
# menu, settings, idle
mut "menu hold 1 s" "if (menu_.heldFor(now, MENU_HOLD_MS) && !menuHoldDone_) {" "if (menu_.heldFor(now, HELD_MS) && !menuHoldDone_) {"
mut "hold release is a short press" "if (!menuHoldDone_) menuShort = true;" "menuShort = true;"
mut "reset scores after 1 s" "if (setHold_ == 7 && !setHoldDone_ && btn_[7].heldFor(now, MENU_HOLD_MS)) {" "if (setHold_ == 7 && !setHoldDone_ && btn_[7].heldFor(now, HELD_MS)) {"
mut "attract at 120 s" "else if (gt_ - lastAct_ >= ATTRACT_MS) setMode(M_ATTRACT);" "else if (gt_ - lastAct_ >= 2 * ATTRACT_MS) setMode(M_ATTRACT);"
mut "attract press not a wake" "if (pm) {  // first press only wakes the menu" "if (false) {  // first press only wakes the menu"
mut "countdown 2 s" "if (t >= 3 * COUNT_STEP_MS) {" "if (t >= 2 * COUNT_STEP_MS) {"
mut "result not locked" "if ((pm && gt_ - g.rAt >= RESULT_LOCK_MS) || gt_ - g.rAt >= RESULT_MS) toMenu();" "if (pm || gt_ - g.rAt >= RESULT_MS) toMenu();"
mut "sound off still beeps" "out_.toneHz = sound_ ? curHz_ : 0;" "out_.toneHz = curHz_;"
mut "lower high score saved" "bool better = lowerIsBetter ? (v > 0 && (hs_[idx] == 0 || v < hs_[idx])) : v > hs_[idx];" "bool better = lowerIsBetter ? (v > 0 && (hs_[idx] == 0 || v < hs_[idx])) : true;"
mut "button test ends after 3 s" "if (gt_ - testAt_ >= 30000) {" "if (gt_ - testAt_ >= 3000) {"
mut "led test without chain" "if (k < N_CELLS) cells[CHAIN[k]][col] = 255;" "if (k < N_CELLS) cells[k][col] = 255;"
# games
mut "whack same cell twice" "while (c == g.wCell);  // never the same cell twice in a row" "while (false);  // never the same cell twice in a row"
mut "whack shrink 5 %" "uint32_t w = (uint32_t)g.wWin * WHACK_SHRINK_PCT / 100u;" "uint32_t w = (uint32_t)g.wWin * 95u / 100u;"
mut "whack no floor" "g.wWin = (uint16_t)(w < WHACK_WIN_MIN ? WHACK_WIN_MIN : w);" "g.wWin = (uint16_t)w;"
mut "whack score below 0" "if (g.wScore > 0) g.wScore--;" "g.wScore--;"
mut "whack mole never times out" "if (reached(gt_, g.wUntil)) whackMole();  // missed" "if (false) whackMole();  // missed"
mut "memory gap 100 ms" "g.mAt = gt_ + MEM_GAP_MS;" "g.mAt = gt_ + 100;"
mut "memory faster from level 1" "for (int i = 1; i < g.mLen; i++) on = on * MEM_FASTER_PCT / 100u;" "for (int i = 0; i < g.mLen; i++) on = on * MEM_FASTER_PCT / 100u;"
mut "memory no 250 ms floor" "g.mOn = (uint16_t)(on < MEM_ON_MIN ? MEM_ON_MIN : on);" "g.mOn = (uint16_t)on;"
mut "memory timeout 6 s" "if (reached(gt_, g.mAt + MEM_PRESS_TIMEOUT_MS)) {" "if (reached(gt_, g.mAt + 6000)) {"
mut "memory wrong press accepted" "if (i != g.seq[g.mIdx]) {" "if (i != g.seq[g.mIdx] && false) {"
mut "memory presses during show" "    if (g.mPhase == 1) {" "    if (false) {"
mut "duel both false start not replayed" "if (f1 && f2) {" "if (false) {"
mut "duel false start point to offender" "duelPoint(f1 ? 2 : 1);" "duelPoint(f1 ? 1 : 2);"
mut "duel cell not mirrored" "bool a = pm & (1u << g.dCell), b = pm & (1u << (15 - g.dCell));" "bool a = pm & (1u << g.dCell), b = pm & (1u << (8 + g.dCell));"
mut "duel same tick not replayed" "if (a && b) {" "if (false) {"
mut "duel wait 1.5-2.5 s" "g.dWaitMs = DUEL_WAIT_MIN + rnd(seed_, DUEL_WAIT_MAX - DUEL_WAIT_MIN + 1);" "g.dWaitMs = DUEL_WAIT_MIN + rnd(seed_, 1000);"
mut "duel to 6" "g.p1 >= DUEL_TARGET || g.p2 >= DUEL_TARGET" "g.p1 > DUEL_TARGET || g.p2 > DUEL_TARGET"
mut "lights no down neighbour on row 2" "if (r < 3) m |= (uint16_t)(1u << (cell + 4));" "if (r < 2) m |= (uint16_t)(1u << (cell + 4));"
mut "lights start may be solved" "} while (g.lBits == 0);  // never already solved" "} while (false);  // never already solved"
mut "lights presses not distinct" "while (chosen & (1u << c));" "while (false);"
mut "lights level + 2 presses" "int k = g.lLevel + 3;" "int k = g.lLevel + 2;"
mut "lights solve not saved" "highScore(3, (uint32_t)g.lLevel, false);" "(void)0;"
mut "tug target may stay" "while (c == old);" "while (false);"
mut "tug win at 9" "bool done = lead >= TUG_WIN_LEAD || lead <= -TUG_WIN_LEAD || reached(gt_, g.tEnd);" "bool done = lead > TUG_WIN_LEAD || lead < -TUG_WIN_LEAD || reached(gt_, g.tEnd);"
mut "tug 50 s" "g.tEnd = gt_ + TUG_GAME_MS;" "g.tEnd = gt_ + 50000;"
mut "tug tie goes to player 1" "endGame(lead, lead > 0 ? 1 : lead < 0 ? 2 : 0);" "endGame(lead, lead >= 0 ? 1 : 2);"
mut "tug pulse from 5" "if (lead >= TUG_PULSE_LEAD || lead <= -TUG_PULSE_LEAD) {" "if (lead > TUG_PULSE_LEAD || lead < -TUG_PULSE_LEAD) {"
# console, web, NVS
mut "password 64 characters" "if ((int)n < PW_MIN || (int)n > PW_MAX) return false;" "if ((int)n < PW_MIN || (int)n > PW_MAX + 1) return false;"
mut "password with spaces" "if (p[i] <= ' ' || p[i] > '~') return false;" "if (p[i] < ' ' || p[i] > '~') return false;"
mut "line limit off by one" "if (lineLen_ >= LINE_LEN) {" "if (lineLen_ >= LINE_LEN - 1) {"
mut "NVS brightness not checked" "if (validBright(bright)) bright_ = (uint8_t)bright;" "bright_ = (uint8_t)bright;"
mut "NVS memory score not checked" "if (hs_[1] > (uint32_t)MEM_MAX) hs_[1] = 0;" "if (false) hs_[1] = 0;"
mut "api set applies before checking sound" "if (hb && (!parseInt(v, b) || !validBright(b))) {" "if (hb && parseInt(v, b) && validBright(b)) bright_ = (uint8_t)b; if (hb && (!parseInt(v, b) || !validBright(b))) {"

echo "$killed/$total mutants killed"
[ "$killed" = "$total" ]
