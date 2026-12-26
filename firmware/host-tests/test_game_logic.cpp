// Host unit tests for the LED button game table firmware logic (game_logic.h). Native g++, no board.
// Copyright (c) 2026 Hawkridge. MIT licence, see firmware/LICENSE.
//
// Covers docs/firmware-spec.md "Host tests": debouncer, the five games (time and random injected), lights-out toggle
// rule and starts, memory timeouts and maximum, duel false start and same-tick replay, whack-a-mole window, tug win
// and time limit, current limiter, CHAIN bijection, TM1637 bit sequence, WS2812B symbols, VSENSE hysteresis, console
// and API parsers, settings ranges, safe boot order, millis() wrap.
#include <stdio.h>

#include <string>
#include <vector>

#include "game_logic.h"

using namespace lbg;

static int checks = 0, fails = 0;
#define CHECK(c) check_((c), #c, __LINE__, "")
#define CHECKD(c, ...)                         \
  do {                                         \
    char d_[200];                              \
    snprintf(d_, sizeof(d_), __VA_ARGS__);     \
    check_((c), #c, __LINE__, d_);             \
  } while (0)
static void check_(bool ok, const char* what, int line, const char* detail) {
  checks++;
  if (!ok) {
    fails++;
    printf("FAIL line %d: %s %s\n", line, what, detail);
  }
}

static double fabs_(double x) { return x < 0 ? -x : x; }

static int popcount16(uint16_t v) {
  int n = 0;
  while (v) { n += v & 1; v >>= 1; }
  return n;
}

// Our own oracle for the lights-out rule (not the one in game_logic.h).
static uint16_t neigh(int cell) {
  uint16_t m = 0;
  int r = cell / 4, c = cell % 4;
  const int d[5][2] = {{0, 0}, {1, 0}, {-1, 0}, {0, 1}, {0, -1}};
  for (int i = 0; i < 5; i++) {
    int rr = r + d[i][0], cc = c + d[i][1];
    if (rr >= 0 && rr < 4 && cc >= 0 && cc < 4) m |= (uint16_t)(1u << (rr * 4 + cc));
  }
  return m;
}

// ------------------------------------------------------------------ simulator around Table
struct Sim {
  Table t;
  Inputs in;
  uint32_t now;
  int ledSends = 0, dispSends = 0, railEdges = 0, sendsWithoutRail = 0;
  uint32_t lastLedAt = 0, lastDispAt = 0, minLedGap = 0xffffffffu, minDispGap = 0xffffffffu;
  uint8_t leds[WS_BYTES];
  uint8_t seg[4];
  bool tmOn = false;
  uint8_t tmBright = 0;
  std::string events;
  uint16_t tone = 0;
  uint16_t toneMax = 0, toneMinNz = 0xffff;
  bool firstLedZero = false, firstDispBlank = false, firstWasEdge = false;

  explicit Sim(uint32_t start = 1000, uint32_t seed = 12345, uint32_t gameClock = 0) : now(start) {
    memset(leds, 0, sizeof(leds));
    memset(seg, 0, sizeof(seg));
    in.vsensePinMv = 2500;  // 5.0 V rail
    t.begin(now, seed, gameClock);
  }
  void tick1() {
    now++;
    const Outputs& o = t.tick(now, in);
    if (o.railEdge) railEdges++;
    if ((o.sendLeds || o.sendDisplay) && !o.railOk) sendsWithoutRail++;
    if (o.sendLeds) {
      if (ledSends == 0) {
        bool z = true;
        for (int i = 0; i < WS_BYTES; i++) z = z && !o.leds[i];
        firstLedZero = z;
        firstWasEdge = o.railEdge;
      } else if (now - lastLedAt < minLedGap) {
        minLedGap = now - lastLedAt;
      }
      ledSends++;
      lastLedAt = now;
      memcpy(leds, o.leds, sizeof(leds));
    }
    if (o.sendDisplay) {
      if (dispSends == 0) firstDispBlank = !o.seg[0] && !o.seg[1] && !o.seg[2] && !o.seg[3];
      else if (now - lastDispAt < minDispGap) minDispGap = now - lastDispAt;
      dispSends++;
      lastDispAt = now;
      memcpy(seg, o.seg, 4);
      tmOn = o.tmOn;
      tmBright = o.tmBright;
    }
    tone = o.toneHz;
    if (tone > toneMax) toneMax = tone;
    if (tone && tone < toneMinNz) toneMinNz = tone;
    if (t.event()) {
      events += t.event();
      events += "\n";
      t.clearEvent();
    }
  }
  void run(uint32_t ms) {
    for (uint32_t i = 0; i < ms; i++) tick1();
  }
  void down(int cell) { in.raw = (uint16_t)(in.raw | (1u << cell)); }
  void up(int cell) { in.raw = (uint16_t)(in.raw & ~(1u << cell)); }
  void tap(int cell, uint32_t holdMs = 40) {  // press accepted 10 ms after down, release 10 ms after up
    down(cell);
    run(holdMs);
    up(cell);
    run(30);
  }
  void railUp() { run(400); }
  int chainPos(int cell) const {
    for (int k = 0; k < N_CELLS; k++)
      if (CHAIN[k] == cell) return k;
    return -1;
  }
  void colour(int cell, uint8_t rgb[3]) const {
    int k = chainPos(cell);
    rgb[0] = leds[3 * k + 1];
    rgb[1] = leds[3 * k];
    rgb[2] = leds[3 * k + 2];
  }
  bool lit(int cell) const {
    uint8_t c[3];
    colour(cell, c);
    return c[0] || c[1] || c[2];
  }
  uint16_t litMask() const {
    uint16_t m = 0;
    for (int i = 0; i < N_CELLS; i++)
      if (lit(i)) m |= (uint16_t)(1u << i);
    return m;
  }
  bool shows(const char* text, bool colon = false) const {
    uint8_t s[4];
    textSeg(text, colon, s);
    return !memcmp(s, seg, 4);
  }
  std::string say(const char* line) {  // console line, returns the reply
    for (const char* p = line; *p; p++) t.feed(now, *p);
    t.feed(now, '\r');
    t.feed(now, '\n');
    std::string r = t.reply() ? t.reply() : "";
    t.clearReply();
    return r;
  }
  void start(int game) {
    std::string r = say(game == 1 ? "game 1" : game == 2 ? "game 2" : game == 3 ? "game 3" : game == 4 ? "game 4" : "game 5");
    CHECKD(r.find("OK starting") == 0, "%s", r.c_str());
    run(3000);
    CHECKD(t.mode() == M_GAME && t.game() == (Game)game, "mode %d game %d", t.mode(), t.game());
  }
};

// ------------------------------------------------------------------ pieces
static void testChain() {
  bool seen[N_CELLS] = {false};
  for (int k = 0; k < N_CELLS; k++) {
    CHECK(CHAIN[k] < N_CELLS && !seen[CHAIN[k]]);
    seen[CHAIN[k]] = true;
    int r = k / 4, i = k % 4;
    int want = r % 2 == 0 ? 4 * r + i : 4 * r + 3 - i;  // serpentine: rows 1 and 3 run right to left
    CHECKD(CHAIN[k] == want, "k %d", k);
  }
  for (int i = 0; i < N_CELLS; i++) CHECK(seen[i]);
  // spec line: CHAIN = {0, 1, 2, 3, 7, 6, 5, 4, 8, 9, 10, 11, 15, 14, 13, 12}
  const uint8_t spec[16] = {0, 1, 2, 3, 7, 6, 5, 4, 8, 9, 10, 11, 15, 14, 13, 12};
  CHECK(!memcmp(spec, CHAIN, 16));
}

static void testDebouncer() {
  Debouncer d;
  uint32_t t = 100;
  int presses = 0, releases = 0, helds = 0;
  // bounce: 1 ms on/off for 20 ms, then held down
  for (int i = 0; i < 20; i++) {
    uint8_t e = d.update(t++, i % 2 == 0);
    presses += !!(e & EV_PRESS);
  }
  CHECK(presses == 0);
  uint32_t downAt = t, pressAt = 0;
  for (int i = 0; i < 100; i++) {
    uint8_t e = d.update(t, true);
    if (e & EV_PRESS) { presses++; pressAt = t; }
    t++;
  }
  CHECKD(presses == 1 && pressAt == downAt + DEBOUNCE_N - 1, "presses %d at %u (down %u)", presses, pressAt, downAt);
  // a 9 ms glitch up is ignored
  for (int i = 0; i < 9; i++) releases += !!(d.update(t++, false) & EV_RELEASE);
  for (int i = 0; i < 20; i++) releases += !!(d.update(t++, true) & EV_RELEASE);
  CHECK(releases == 0);
  // held after 1000 ms from acceptance, once
  uint32_t heldAt = 0;
  while (t < pressAt + 1500) {
    uint8_t e = d.update(t, true);
    if (e & EV_HELD) { helds++; heldAt = t; }
    t++;
  }
  CHECKD(helds == 1 && heldAt == pressAt + HELD_MS, "helds %d at %u", helds, heldAt);
  for (int i = 0; i < 20; i++) releases += !!(d.update(t++, false) & EV_RELEASE);
  CHECK(releases == 1);
  // a tap released 995 ms after acceptance: its release is being debounced at 1000 ms -> never held
  Debouncer e2;
  t = 5000;
  uint32_t acc = 0;
  helds = 0;
  for (int i = 0; i < 2000; i++) {
    bool raw = !acc || t < acc + 995;
    uint8_t e = e2.update(t, raw);
    if (e & EV_PRESS) acc = t;
    if (e & EV_HELD) helds++;
    t++;
  }
  CHECK(acc && helds == 0 && !e2.stable);
  // millis wrap
  Debouncer w;
  t = 0xffffffffu - 5;
  uint32_t pw = 0;
  bool hw = false;
  for (int i = 0; i < 1100; i++) {
    uint8_t e = w.update(t, true);
    if (e & EV_PRESS) pw = t;
    if (e & EV_HELD) hw = true;
    t++;
  }
  CHECK(pw == 0xffffffffu - 5 + DEBOUNCE_N - 1);
  CHECK(hw);
}

static void testRail() {
  Rail r;
  uint32_t t = 0;
  int ev = 0;
  int okAt = -1;
  for (int i = 0; i < 400; i++, t++) {
    int e = r.update(t, 2500);
    if (e == Rail::BECAME_OK) { ev++; okAt = (int)t; }
  }
  CHECKD(ev == 1 && okAt == 200 && r.mv == 5000, "ok at %d mv %u", okAt, r.mv);
  // a single low sample (median of 5) does not drop it
  r.update(t, 0);
  for (int i = 0; i < 49; i++) r.update(++t, 0);
  t++;
  for (int i = 0; i < 300; i++, t++) CHECK(r.update(t, 2500) != Rail::LOST);
  CHECK(r.ok);
  // hysteresis: 4300 mV stays ok, 4180 drops, 4300 does not come back, 4400 does
  for (int i = 0; i < 400; i++, t++) r.update(t, 2150);
  CHECK(r.ok && r.mv == 4300);
  int lost = 0;
  for (int i = 0; i < 400; i++, t++) lost += r.update(t, 2090) == Rail::LOST;
  CHECK(lost == 1 && !r.ok);
  for (int i = 0; i < 400; i++, t++) r.update(t, 2150);
  CHECK(!r.ok);
  for (int i = 0; i < 400; i++, t++) r.update(t, 2200);
  CHECK(r.ok && r.mv == 4400);
  // one high spike among low samples does not switch it on (median of 5)
  Rail h;
  for (int i = 0; i < 4; i++) h.update(i * 50, 1000);
  CHECK(h.update(200, 2500) == Rail::NONE && !h.ok && h.mv == 2000);
  // across the millis() wrap: still one sample per 50 ms
  Rail wr;
  int samples = 0;
  uint8_t lastIdx = wr.idx;
  for (uint32_t k = 0, tt = 0xffffffffu - 120; k < 400; k++, tt++) {
    wr.update(tt, 2500);
    if (wr.idx != lastIdx) samples++;
    lastIdx = wr.idx;
  }
  CHECKD(samples == 8 && wr.ok, "samples %d in 400 ms across the wrap", samples);
  // sampled every 50 ms: 49 ms of 0 after one good sample change nothing
  Rail s;
  for (int i = 0; i < 5; i++) s.update(i * 50, 2500);
  CHECK(s.ok);
  int n = s.n;
  s.update(201, 0);
  s.update(249, 0);
  CHECK(s.ok && s.n == n);
}

static void testFont() {
  uint8_t s[4];
  textSeg("GAME", false, s);
  CHECK(s[0] == 0x3D && s[1] == 0x77 && s[2] == 0x37 && s[3] == 0x79);
  textSeg("0123", true, s);
  CHECK(s[0] == 0x3F && s[1] == (0x06 | 0x80) && s[2] == 0x5B && s[3] == 0x4F);
  const char* chars = "0123456789AbCdEFHLPrtUno- ";
  const uint8_t want[] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F, 0x77, 0x7C, 0x39,
                          0x5E, 0x79, 0x71, 0x76, 0x38, 0x73, 0x50, 0x78, 0x3E, 0x54, 0x5C, 0x40, 0x00};
  for (int i = 0; chars[i]; i++) CHECKD(glyph(chars[i]) == want[i], "char %c", chars[i]);
  textSeg("12", false, s);
  CHECK(s[0] == 0x06 && s[1] == 0x5B && !s[2] && !s[3]);
}

// TM1637 receiver model: start = DIO falls while CLK high, stop = DIO rises while CLK high, data sampled on the
// CLK rising edge LSB first, ninth rising edge = ACK slot.
struct TmRx {
  std::vector<std::vector<uint8_t> > tx;
  int acks = 0, ackLow = 0, oneLine = 0, steps = 0, dataChangeHigh = 0, badStop = 0;
};
static TmRx tmDecode(const TmStep* s, int n) {
  TmRx rx;
  uint8_t clk = 1, dio = 1, byte = 0;
  int bit = 0;
  bool in = false;
  std::vector<uint8_t> cur;
  for (int i = 0; i < n; i++) {
    rx.steps++;
    int changed = (s[i].clk != clk) + (s[i].dio != dio);
    if (changed == 1) rx.oneLine++;
    if (s[i].clk != clk) {
      clk = s[i].clk;
      if (clk && in) {
        if (bit < 8) {
          byte = (uint8_t)(byte | (dio << bit));
          bit++;
        } else {
          rx.acks++;
          if (!dio) rx.ackLow++;
          cur.push_back(byte);
          byte = 0;
          bit = 0;
        }
      }
    }
    if (s[i].dio != dio) {
      dio = s[i].dio;
      if (clk) {
        if (!dio) {
          in = true;
          cur.clear();
          bit = 0;
          byte = 0;
        } else {
          if (!in || bit > 1) rx.badStop++;  // the stop's own CLK rise (DIO low) may count as one data clock
          if (in) rx.tx.push_back(cur);
          in = false;
        }
      }
    }
  }
  if (clk != 1 || dio != 1) rx.badStop++;  // lines idle high at the end
  return rx;
}

static void testTm1637() {
  uint8_t seg[4];
  textSeg("12", true, seg);
  seg[2] = 0x5B;
  seg[3] = 0xFF;
  TmStep st[TM_MAX_STEPS];
  int n = tmFrame(seg, 5, true, st);
  CHECKD(n > 0 && n < TM_MAX_STEPS, "steps %d", n);
  TmRx rx = tmDecode(st, n);
  CHECKD(rx.oneLine == rx.steps, "one line per step %d/%d", rx.oneLine, rx.steps);
  CHECK(rx.badStop == 0);
  CHECKD(rx.tx.size() == 3, "transactions %d", (int)rx.tx.size());
  if (rx.tx.size() == 3) {
    CHECK(rx.tx[0].size() == 1 && rx.tx[0][0] == 0x40);
    CHECK(rx.tx[1].size() == 5 && rx.tx[1][0] == 0xC0 && rx.tx[1][1] == seg[0] && rx.tx[1][2] == seg[1] &&
          rx.tx[1][3] == 0x5B && rx.tx[1][4] == 0xFF);
    CHECK(rx.tx[2].size() == 1 && rx.tx[2][0] == (0x88 | 5));
  }
  CHECKD(rx.acks == 7 && rx.ackLow == 7, "acks %d low %d", rx.acks, rx.ackLow);
  // display off
  n = tmFrame(seg, 7, false, st);
  rx = tmDecode(st, n);
  CHECK(rx.tx.size() == 3 && rx.tx[2][0] == 0x80);
  // the whole frame stays well inside the 10 ms loop budget at 20 us per step
  CHECKD(n * TM_HALF_US < 6000, "frame %u us", (unsigned)(n * TM_HALF_US));
  printf("info tm1637 frame: %d steps x %u us = %u us\n", n, (unsigned)TM_HALF_US, (unsigned)(n * TM_HALF_US));
}

static void testWs2812() {
  uint8_t bytes[2] = {0xA5, 0x01};
  Sym s[17];
  int n = wsSymbols(bytes, 2, s);
  CHECK(n == 17);
  const char* bits = "1010010100000001";
  for (int i = 0; i < 16; i++) {
    bool one = bits[i] == '1';
    CHECKD(s[i].l0 == 1 && s[i].l1 == 0 && s[i].d0 == (one ? WS_T1H : WS_T0H) && s[i].d1 == (one ? WS_T1L : WS_T0L),
           "bit %d", i);
  }
  CHECK(s[16].l0 == 0 && s[16].l1 == 0 && (uint32_t)s[16].d0 + s[16].d1 == WS_RESET_TICKS);
  // datasheet S37: T0H 0.40, T1H 0.80, T0L 0.85, T1L 0.45 us (+-150 ns), period 1.25 us (+-600 ns), reset >= 50 us
  double tick = 1e9 / WS_RMT_HZ;
  CHECK(fabs_(WS_T0H * tick - 400) <= 150 && fabs_(WS_T1H * tick - 800) <= 150);
  CHECK(fabs_(WS_T0L * tick - 850) <= 150 && fabs_(WS_T1L * tick - 450) <= 150);
  CHECK(fabs_((WS_T0H + WS_T0L) * tick - 1250) <= 600 && fabs_((WS_T1H + WS_T1L) * tick - 1250) <= 600);
  CHECK(WS_RESET_TICKS * tick >= 50000 && WS_RESET_TICKS / 2 < 32768);
  CHECK(WS_SYMS == 16 * 24 + 1);
  // encodeChain: GRB in chain order
  uint8_t cells[N_CELLS][3], out[WS_BYTES];
  for (int i = 0; i < N_CELLS; i++) {
    cells[i][0] = (uint8_t)i;
    cells[i][1] = (uint8_t)(100 + i);
    cells[i][2] = (uint8_t)(200 + i);
  }
  encodeChain(cells, out);
  for (int k = 0; k < N_CELLS; k++)
    CHECKD(out[3 * k] == 100 + CHAIN[k] && out[3 * k + 1] == CHAIN[k] && out[3 * k + 2] == 200 + CHAIN[k], "k %d", k);
}

static void testLimiter() {
  uint8_t px[40][3];
  memset(px, 255, sizeof(px));
  CHECK(estimateMa(px, 16) == 960);
  limitCurrent(px, 16, LED_MAX_MA);
  CHECK(px[0][0] == 255 && px[15][2] == 255);  // 16 pixels full white: 960 mA, no scaling
  limitCurrent(px, 40, LED_MAX_MA);            // 40 pixels: 2400 mA -> scaled
  uint32_t e = estimateMa(px, 40);
  CHECKD(e <= LED_MAX_MA && e >= LED_MAX_MA - 30, "est %u", (unsigned)e);
  CHECK(px[0][0] == px[0][1] && px[0][1] == px[39][2] && px[0][0] == 255u * 1500 / 2400);
  // mixed colours keep their ratio
  uint8_t q[30][3];
  for (int i = 0; i < 30; i++) { q[i][0] = 255; q[i][1] = 128; q[i][2] = 255; }
  limitCurrent(q, 30, 1000);
  CHECK(estimateMa(q, 30) <= 1000 && q[0][1] * 2 <= q[0][0] + 2 && q[0][1] * 2 + 2 >= q[0][0]);
  // brightness first
  uint8_t b[1][3] = {{255, 100, 0}};
  applyBrightness(b, 1, 50);
  CHECK(b[0][0] == 127 && b[0][1] == 50 && b[0][2] == 0);
}

struct Rec {
  std::vector<std::pair<char, int> > calls;
  void outLow(int p) { calls.push_back(std::make_pair('L', p)); }
  void inPullup(int p) { calls.push_back(std::make_pair('U', p)); }
};

static void testSafeBoot() {
  Rec r;
  safeBoot(r);
  CHECK(r.calls.size() == 4 + 17);
  CHECK(r.calls[0] == std::make_pair('L', PIN_LED_DATA) && r.calls[1] == std::make_pair('L', PIN_TM_CLK) &&
        r.calls[2] == std::make_pair('L', PIN_TM_DIO) && r.calls[3] == std::make_pair('L', PIN_BUZZER));
  for (int i = 0; i < 16; i++) CHECK(r.calls[4 + i] == std::make_pair('U', BTN_PINS[i]));
  CHECK(r.calls[20] == std::make_pair('U', PIN_MENU));
  // pin map: 16 distinct button pins, none of them a strap/USB/UART/flash/PSRAM/RGB pin
  const int bad[] = {0, 3, 45, 46, 19, 20, 43, 44, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 48};
  int all[] = {PIN_VSENSE, PIN_LED_DATA, PIN_TM_CLK, PIN_TM_DIO, PIN_BUZZER, PIN_MENU};
  std::vector<int> pins(all, all + 6);
  for (int i = 0; i < 16; i++) pins.push_back(BTN_PINS[i]);
  for (size_t i = 0; i < pins.size(); i++) {
    for (size_t j = i + 1; j < pins.size(); j++) CHECK(pins[i] != pins[j]);
    for (size_t k = 0; k < sizeof(bad) / sizeof(bad[0]); k++) CHECK(pins[i] != bad[k]);
  }
}

// ------------------------------------------------------------------ table
static void testBootAndRail() {
  Sim s;
  s.in.vsensePinMv = 1000;  // USB only: rail 2 V
  s.run(10000);
  CHECK(s.ledSends == 0 && s.dispSends == 0 && s.railEdges == 0);
  CHECK(s.events.find("no 5 V rail") != std::string::npos);
  size_t a = s.events.find("no 5 V rail");
  CHECK(s.events.find("no 5 V rail", a + 1) == std::string::npos);  // printed once
  CHECK(s.say("game 1").find("ERR no 5 V rail") == 0);
  CHECK(s.say("test leds").find("ERR no 5 V rail") == 0);
  s.tap(0);
  s.run(1000);
  CHECK(s.t.mode() == M_MENU && s.toneMax == 0 && s.ledSends == 0);
  // rail comes up: all-off + blank first, then the menu
  s.in.vsensePinMv = 2500;
  s.run(400);
  CHECK(s.railEdges == 1 && s.firstWasEdge && s.firstLedZero && s.firstDispBlank);
  CHECK(s.ledSends >= 2 && s.shows("GAME"));
  for (int i = 0; i < 5; i++) CHECKD(s.lit(i), "menu cell %d", i);
  for (int i = 5; i < 16; i++) CHECK(!s.lit(i));
  uint8_t c[3];
  s.colour(0, c);
  CHECKD(c[0] == 127 && c[1] == 0 && c[2] == 0, "red at 50 %%: %d %d %d", c[0], c[1], c[2]);
  s.colour(2, c);
  CHECK(c[0] == 127 && c[1] == 48 && c[2] == 0);  // duel orange 255,96,0 at 50 %
  CHECK(s.tmOn && s.tmBright == 3);
  CHECK(s.sendsWithoutRail == 0);
  CHECK(s.events.find("5 V rail ok") != std::string::npos);
}

static void testWhack() {
  Sim s(1000, 777);
  s.railUp();
  s.start(1);
  CHECK(s.t.g.wWin == 1200 && s.t.g.wScore == 0);
  s.run(60);
  CHECKD(s.shows("  30"), "seg %02x %02x %02x %02x", s.seg[0], s.seg[1], s.seg[2], s.seg[3]);
  CHECK(s.litMask() == (1u << s.t.g.wCell));
  // wrong cell at score 0 stays 0, a hit scores and shrinks the window
  int wrong = (s.t.g.wCell + 1) % 16;
  s.tap(wrong);
  CHECK(s.t.g.wScore == 0);
  uint32_t win = 1200;
  int hits = 0;
  uint8_t prev = s.t.g.wCell;
  bool repeat = false;
  while (hits < 10) {
    s.tap(s.t.g.wCell);
    hits++;
    win = win * 96 / 100;
    if (win < 350) win = 350;
    CHECKD(s.t.g.wWin == win, "hit %d win %u want %u", hits, s.t.g.wWin, (unsigned)win);
    if (s.t.g.wCell == prev) repeat = true;
    prev = s.t.g.wCell;
  }
  CHECK(s.t.g.wScore == 10 && !repeat);
  s.tap((s.t.g.wCell + 3) % 16);
  CHECK(s.t.g.wScore == 9);
  // timeout: the mole moves, the score and window stay
  uint8_t c0 = s.t.g.wCell;
  uint16_t w0 = s.t.g.wWin;
  s.run(w0 + 5);
  CHECK(s.t.g.wCell != c0 && s.t.g.wScore == 9 && s.t.g.wWin == w0);
  // let it run out: result after exactly 30 s of game time
  while (s.t.mode() == M_GAME) s.tick1();
  CHECK(s.t.mode() == M_RESULT && s.t.g.rScore == 9);
  CHECK(s.t.scores()[0] == 9 && (s.t.takeSave() & SAVE_SCORES));
  s.run(60);
  CHECK(s.shows("   9"));
  CHECK(s.events.find("new high score whack 9") != std::string::npos);
  // the result ignores presses for 1 s, then a press returns to the menu
  s.tap(0);
  CHECK(s.t.mode() == M_RESULT);
  s.run(1000);
  s.tap(0);
  CHECK(s.t.mode() == M_MENU);
  // window floor and no repeats over many moles
  Sim f(1000, 4242);
  f.railUp();
  f.start(1);
  int n = 0;
  prev = f.t.g.wCell;
  while (n < 40 && f.t.mode() == M_GAME) {
    f.tap(f.t.g.wCell, 20);
    if (f.t.g.wCell == prev) repeat = true;
    prev = f.t.g.wCell;
    n++;
  }
  CHECKD(f.t.g.wWin == 350 && !repeat, "win %u", f.t.g.wWin);
  // the window is the time a mole stays: measure
  uint8_t cc = f.t.g.wCell;
  uint32_t t0 = f.t.gameTime();
  while (f.t.g.wCell == cc && f.t.mode() == M_GAME) f.tick1();
  CHECKD(f.t.gameTime() - t0 <= 350 && f.t.gameTime() - t0 >= 280, "stay %u", (unsigned)(f.t.gameTime() - t0));
  // 1000 timeouts: never the same cell twice
  Sim m(1000, 99);
  m.railUp();
  m.start(1);
  prev = m.t.g.wCell;
  int moves = 0;
  while (m.t.mode() == M_GAME) {
    m.tick1();
    if (m.t.g.wCell != prev) moves++;
    prev = m.t.g.wCell;
  }
  CHECKD(moves >= 23 && moves <= 25, "moves %d in 30 s at 1200 ms", moves);
}

static void testWhackLowerNotSaved() {
  Sim s(1000, 5);
  s.railUp();
  uint32_t hs[5] = {50, 0, 0, 0, 0};
  s.t.loadScores(hs);
  s.start(1);
  s.tap(s.t.g.wCell);
  while (s.t.mode() == M_GAME) s.tick1();
  CHECK(s.t.scores()[0] == 50 && !(s.t.takeSave() & SAVE_SCORES));
}

static void testMemory() {
  Sim s(1000, 31337);
  s.railUp();
  s.start(2);
  CHECK(s.t.g.mLen == 1 && s.t.g.mOn == 500);
  // pause 600 ms, then the cell lights for 500 ms
  uint32_t t0 = s.t.gameTime();
  while (!s.t.g.mLitOn) s.tick1();
  CHECKD(s.t.gameTime() - t0 == 600, "pause %u", (unsigned)(s.t.gameTime() - t0));
  uint32_t on0 = s.t.gameTime();
  s.run(20);
  CHECK(s.litMask() == (1u << s.t.g.seq[0]));
  while (s.t.g.mLitOn) s.tick1();
  CHECKD(s.t.gameTime() - on0 == 500, "on %u", (unsigned)(s.t.gameTime() - on0));
  // a press while the sequence is shown is ignored
  CHECK(s.t.g.mPhase == 1);
  s.down((s.t.g.seq[0] + 1) % 16);
  s.run(100);
  s.up((s.t.g.seq[0] + 1) % 16);
  s.run(100);
  CHECK(s.t.mode() == M_GAME && s.t.g.mPhase == 2);
  s.tap(s.t.g.seq[0]);
  CHECK(s.t.g.mLen == 2 && s.t.g.mOn == 475);
  // level 2: two cells, gap 150 between them
  while (!s.t.g.mLitOn) s.tick1();
  uint32_t a = s.t.gameTime();
  while (s.t.g.mLitOn) s.tick1();
  uint32_t b = s.t.gameTime();
  while (!s.t.g.mLitOn) s.tick1();
  uint32_t c = s.t.gameTime();
  CHECKD(b - a == 475 && c - b == 150, "on %u gap %u", (unsigned)(b - a), (unsigned)(c - b));
  while (s.t.g.mPhase != 2) s.tick1();
  s.tap(s.t.g.seq[0]);
  s.tap(s.t.g.seq[1]);
  CHECK(s.t.g.mLen == 3);
  // on-time per level: 500 x 0.95^(n-1), at least 250
  uint32_t on = 500;
  for (int lv = 1; lv <= 20; lv++) {
    uint32_t want = on < 250 ? 250 : on;
    Sim q(1000, 7);
    q.railUp();
    q.start(2);
    while (q.t.g.mLen < lv) {
      while (q.t.g.mPhase != 2) q.tick1();
      for (int i = 0; i < q.t.g.mLen; i++) q.tap(q.t.g.seq[i], 15);
    }
    CHECKD(q.t.g.mOn == want, "level %d on %u want %u", lv, q.t.g.mOn, (unsigned)want);
    on = on * 95 / 100;
    if (lv == 20) CHECK(q.t.g.mOn == 250);
  }
  // wrong press ends: score = longest correct sequence (2)
  while (s.t.g.mPhase != 2) s.tick1();
  s.tap(s.t.g.seq[0]);
  s.tap((s.t.g.seq[1] + 5) % 16);
  CHECK(s.t.mode() == M_RESULT && s.t.g.rScore == 2 && s.t.scores()[1] == 2);
  // timeout: 5 s after the last press
  Sim tmo(1000, 11);
  tmo.railUp();
  tmo.start(2);
  while (tmo.t.g.mPhase != 2) tmo.tick1();
  tmo.tap(tmo.t.g.seq[0]);
  while (tmo.t.g.mPhase != 2) tmo.tick1();
  tmo.tap(tmo.t.g.seq[0]);
  uint32_t last = tmo.t.gameTime();
  tmo.run(4900);
  CHECK(tmo.t.mode() == M_GAME);
  while (tmo.t.mode() == M_GAME) tmo.tick1();
  // the press was accepted 60 ms before `last` (tap = 40 ms down + 30 ms up, accepted at 10 ms)
  CHECKD(tmo.t.gameTime() - last + 60 == 5000, "timeout after %u", (unsigned)(tmo.t.gameTime() - last + 60));
  CHECK(tmo.t.g.rScore == 1);
  // no press at all after the first show: also 5 s
  Sim t2(1000, 12);
  t2.railUp();
  t2.start(2);
  while (t2.t.g.mPhase != 2) t2.tick1();
  uint32_t ip = t2.t.gameTime();
  while (t2.t.mode() == M_GAME) t2.tick1();
  CHECK(t2.t.gameTime() - ip == 5000 && t2.t.g.rScore == 0);
  // maximum length 64
  Sim mx(1000, 2024);
  mx.railUp();
  mx.start(2);
  while (mx.t.mode() == M_GAME) {
    while (mx.t.g.mPhase != 2 && mx.t.mode() == M_GAME) mx.tick1();
    int len = mx.t.g.mLen;
    for (int i = 0; i < len && mx.t.mode() == M_GAME; i++) mx.tap(mx.t.g.seq[i], 12);
    if (len > 64) break;
  }
  CHECKD(mx.t.mode() == M_RESULT && mx.t.g.rScore == 64 && mx.t.g.mLen == 64, "len %d score %ld", mx.t.g.mLen,
         (long)mx.t.g.rScore);
  CHECK(mx.t.scores()[1] == 64);
}

static void testDuel() {
  Sim s(1000, 555);
  s.railUp();
  s.start(3);
  CHECK(s.t.g.dPhase == 0 && s.shows("0000", true));
  // player 1 false start -> point to player 2
  s.tap(3);
  CHECK(s.t.g.p2 == 1 && s.t.g.p1 == 0 && s.events.find("player 1 false start") != std::string::npos);
  s.run(DUEL_ROUND_END_MS + 5);
  CHECK(s.t.g.dPhase == 0);
  // both false start in the same tick -> replayed
  s.down(1);
  s.down(14);
  s.run(40);
  s.up(1);
  s.up(14);
  s.run(30);
  CHECK(s.t.g.p1 == 0 && s.t.g.p2 == 1 && s.events.find("both false start") != std::string::npos);
  // lit: mirrored cells; same tick -> replay
  while (s.t.g.dPhase != 1) s.tick1();
  s.run(20);
  int c1 = s.t.g.dCell, c2 = 15 - c1;
  CHECK(c1 < 8 && (3 - c1 / 4) * 4 + (3 - c1 % 4) == c2);
  CHECK(s.litMask() == ((1u << c1) | (1u << c2)));
  s.down(c1);
  s.down(c2);
  s.run(40);
  s.up(c1);
  s.up(c2);
  s.run(30);
  CHECK(s.t.g.p1 == 0 && s.t.g.p2 == 1 && s.t.g.dPhase == 0 && s.events.find("same tick") != std::string::npos);
  // a press on another cell of your half after the light: ignored
  while (s.t.g.dPhase != 1) s.tick1();
  s.tap((s.t.g.dCell + 1) % 8);
  CHECK(s.t.g.dPhase == 1 && s.t.g.p1 == 0);
  s.tap(s.t.g.dCell);  // player 1 wins the round
  CHECK(s.t.g.p1 == 1 && s.t.g.dPhase == 2);
  CHECK(s.t.scores()[2] > 0 && s.t.scores()[2] < 200);
  s.run(DUEL_ROUND_END_MS + 60);
  CHECKD(s.shows("0101", true), "seg %02x %02x", s.seg[2], s.seg[3]);
  // player 2 takes 4 more
  for (int r = 0; r < 4; r++) {
    while (s.t.g.dPhase != 1) s.tick1();
    s.tap(15 - s.t.g.dCell);
    while (s.t.g.dPhase == 2 && s.t.mode() == M_GAME) s.tick1();
  }
  CHECKD(s.t.mode() == M_RESULT && s.t.g.rWinner == 2 && s.t.g.p2 == 5 && s.t.g.p1 == 1, "mode %d p1 %d p2 %d",
         s.t.mode(), s.t.g.p1, s.t.g.p2);
  CHECK(s.events.find("duel over: player 2 wins") != std::string::npos);
  // the result shows the winner's half
  s.run(160);
  uint16_t m = s.litMask();
  CHECK((m & 0x00FF) == 0);
  // waits are random 1.5-5 s
  Sim w(1000, 9);
  w.railUp();
  w.start(3);
  uint32_t mn = 99999, mxw = 0;
  for (int r = 0; r < 300; r++) {
    if (w.t.g.dWaitMs < mn) mn = w.t.g.dWaitMs;
    if (w.t.g.dWaitMs > mxw) mxw = w.t.g.dWaitMs;
    while (w.t.g.dPhase != 1) w.tick1();
    uint32_t lit = w.t.gameTime();
    (void)lit;
    w.down(w.t.g.dCell);
    w.run(15);
    w.up(w.t.g.dCell);
    while (w.t.g.dPhase == 2 || w.t.g.dPhase == 1) {
      w.tick1();
      if (w.t.mode() != M_GAME) break;
    }
    if (w.t.mode() != M_GAME) w.start(3);
  }
  CHECKD(mn >= 1500 && mn < 1700 && mxw <= 5000 && mxw > 4800, "min %u max %u", (unsigned)mn, (unsigned)mxw);
  // the light comes exactly dWaitMs after the round starts
  Sim e(1000, 3);
  e.railUp();
  e.start(3);
  uint32_t st = e.t.gameTime(), wait = e.t.g.dWaitMs;
  while (e.t.g.dPhase != 1) e.tick1();
  CHECK(e.t.gameTime() - st == wait);
}

static void testLights() {
  // toggle rule (own oracle): corner, edge, centre
  Sim s(1000, 77);
  s.railUp();
  s.start(4);
  const int cells[3] = {0, 2, 5};
  const uint16_t want[3] = {(1 << 0) | (1 << 1) | (1 << 4), (1 << 1) | (1 << 2) | (1 << 3) | (1 << 6),
                            (1 << 1) | (1 << 4) | (1 << 5) | (1 << 6) | (1 << 9)};
  for (int i = 0; i < 3; i++) {
    CHECK(neigh(cells[i]) == want[i]);
    uint16_t before = s.t.g.lBits;
    if ((before ^ want[i]) == 0) continue;
    s.tap(cells[i]);
    CHECKD((uint16_t)(before ^ s.t.g.lBits) == want[i], "cell %d", cells[i]);
    s.tap(cells[i]);  // undo
    CHECK(s.t.g.lBits == before);
  }
  CHECK(s.t.g.lMoves == 6 && s.shows("   6"));
  s.run(60);
  CHECK(s.litMask() == s.t.g.lBits);
  // starts: (level + 3) distinct presses from all-off, never solved
  for (int lv = 1; lv <= 15; lv++) {
    for (int k = 0; k < 50; k++) {
      s.t.lightsNew(lv);
      int want = lv + 3 > 16 ? 16 : lv + 3;
      CHECKD(popcount16(s.t.g.lPressed) == want, "level %d", lv);
      uint16_t x = 0;
      for (int c = 0; c < 16; c++)
        if (s.t.g.lPressed & (1u << c)) x ^= neigh(c);
      CHECK(x == s.t.g.lBits && s.t.g.lBits != 0);
    }
  }
  // the weight with the most cancelling press sets: generate until a retry happened
  int best = 0, bestW = 0;
  int nullCount[17] = {0};
  for (uint32_t m = 1; m < 65536; m++) {
    uint16_t x = 0;
    for (int c = 0; c < 16; c++)
      if (m & (1u << c)) x ^= neigh(c);
    if (!x) nullCount[popcount16((uint16_t)m)]++;
  }
  for (int w = 4; w <= 16; w++)
    if (nullCount[w] > best) { best = nullCount[w]; bestW = w; }
  CHECKD(best > 0, "null sets %d at weight %d", best, bestW);
  uint32_t r0 = s.t.g.lRetries;
  for (int k = 0; k < 40000 && s.t.g.lRetries == r0; k++) {
    s.t.lightsNew(bestW - 3);
    CHECK(s.t.g.lBits != 0);
  }
  CHECKD(s.t.g.lRetries > r0, "retries %u (weight %d)", (unsigned)(s.t.g.lRetries - r0), bestW);
  printf("info lights out: %d cancelling press sets of weight %d; a start was regenerated %u time(s)\n", best, bestW,
         (unsigned)(s.t.g.lRetries - r0));
  // solve level 1 by pressing the same cells again
  Sim p(1000, 1234);
  p.railUp();
  p.start(4);
  uint16_t pr = p.t.g.lPressed;
  for (int c = 0; c < 16; c++)
    if (pr & (1u << c)) p.tap(c);
  CHECK(p.t.g.lBits == 0 && p.t.g.lSolved && p.t.scores()[3] == 1);
  CHECK(p.events.find("level 1 solved in 4 moves") != std::string::npos);
  p.run(LIGHTS_SOLVED_MS + 5);
  CHECK(p.t.g.lLevel == 2 && !p.t.g.lSolved && popcount16(p.t.g.lPressed) == 5 && p.t.g.lMoves == 0);
  CHECK(p.t.mode() == M_GAME);
  // the menu ends it; the solved level stays saved
  p.in.menuRaw = true;
  p.run(50);
  p.in.menuRaw = false;
  p.run(30);
  CHECK(p.t.mode() == M_MENU && p.t.scores()[3] == 1);
}

static void testTug() {
  Sim s(1000, 808);
  s.railUp();
  s.start(5);
  CHECK(s.t.g.t1 < 8 && s.t.g.t2 >= 8);
  s.run(20);
  CHECK(s.litMask() == ((1u << s.t.g.t1) | (1u << s.t.g.t2)));
  bool sameCell = false, outside = false;
  for (int i = 0; i < 4; i++) {
    uint8_t o = s.t.g.t1;
    s.tap(o);
    if (s.t.g.t1 == o) sameCell = true;
    if (s.t.g.t1 >= 8) outside = true;
  }
  uint8_t o2 = s.t.g.t2;
  s.tap(o2);
  CHECK(s.t.g.t2 != o2 && s.t.g.t2 >= 8);
  CHECK(!sameCell && !outside && s.t.g.h1 == 4 && s.t.g.h2 == 1);
  CHECK(s.shows("1  3"));
  // lead 4: player 1's half pulses (non-target cells), player 2's half does not
  s.tap(s.t.g.t1);
  CHECK(s.t.g.h1 - s.t.g.h2 == 4);
  bool pulseSeen = false, p2half = false;
  for (int i = 0; i < 800; i++) {
    s.tick1();
    uint16_t m = s.litMask() & (uint16_t)~((1u << s.t.g.t1) | (1u << s.t.g.t2));
    if (m & 0x00FF) pulseSeen = true;
    if (m & 0xFF00) p2half = true;
  }
  CHECK(pulseSeen && !p2half);
  // pressing a dark cell does nothing
  int dark = (s.t.g.t1 + 1) % 8;
  int32_t h = s.t.g.h1;
  s.tap(dark);
  CHECK(s.t.g.h1 == h);
  // lead 8 wins
  while (s.t.mode() == M_GAME) s.tap(s.t.g.t1, 15);
  CHECK(s.t.g.rWinner == 1 && s.t.g.rScore == 8 && s.t.scores()[4] == 9);
  s.run(60);
  CHECK(s.shows("P1"));
  // 80 alternating hits: every target jumps to another cell of the same half
  Sim al(1000, 31);
  al.railUp();
  al.start(5);
  bool stay = false, wrongHalf = false;
  for (int i = 0; i < 40; i++) {
    uint8_t a1 = al.t.g.t1;
    al.tap(a1, 15);
    stay = stay || al.t.g.t1 == a1;
    wrongHalf = wrongHalf || al.t.g.t1 >= 8;
    uint8_t a2 = al.t.g.t2;
    al.tap(a2, 15);
    stay = stay || al.t.g.t2 == a2;
    wrongHalf = wrongHalf || al.t.g.t2 < 8;
  }
  CHECK(!stay && !wrongHalf && al.t.g.h1 == 40 && al.t.g.h2 == 40 && al.t.mode() == M_GAME);
  // time limit 60 s: leader at the bell, and a draw
  Sim t(1000, 21);
  t.railUp();
  t.start(5);
  t.tap(t.t.g.t2);
  t.tap(t.t.g.t2);
  t.tap(t.t.g.t1);
  uint32_t st = t.t.gameTime();
  while (t.t.mode() == M_GAME) t.tick1();
  CHECK(t.t.g.rWinner == 2 && t.t.g.rScore == -1);
  CHECKD(t.t.gameTime() - st + 220 >= 59990 && t.t.gameTime() - st + 220 <= 60010, "game %u",
         (unsigned)(t.t.gameTime() - st));
  Sim d(1000, 22);
  d.railUp();
  d.start(5);
  d.tap(d.t.g.t1);
  d.tap(d.t.g.t2);
  while (d.t.mode() == M_GAME) d.tick1();
  d.run(60);
  CHECK(d.t.g.rWinner == 0 && d.events.find("tug over: draw") != std::string::npos && d.shows("----"));
}

static void testMenuAndSettings() {
  Sim s(1000, 1);
  s.railUp();
  s.t.takeSave();
  s.start(1);
  s.tap(s.t.g.wCell);
  // short press aborts; score not saved
  s.in.menuRaw = true;
  s.run(200);
  s.in.menuRaw = false;
  s.run(30);
  CHECK(s.t.mode() == M_MENU && s.t.scores()[0] == 0 && s.t.takeSave() == 0);
  CHECK(s.events.find("game aborted, score not saved") != std::string::npos);
  // pressing a menu cell starts the countdown 3-2-1 with three beeps then the go tone
  s.tap(4);
  CHECK(s.t.mode() == M_COUNT && s.t.game() == G_TUG);
  s.run(60);
  CHECK(s.shows("   3"));
  s.run(1000);
  CHECK(s.shows("   2"));
  s.run(1000);
  CHECK(s.shows("   1"));
  s.run(1000);
  CHECK(s.t.mode() == M_GAME);
  // a non-game cell in the menu does nothing
  s.in.menuRaw = true;
  s.run(100);
  s.in.menuRaw = false;
  s.run(30);
  s.tap(9);
  CHECK(s.t.mode() == M_MENU);
  // hold 3 s: settings, at exactly 3 s after the press was accepted; the release is not a short press
  s.in.menuRaw = true;
  s.run(DEBOUNCE_N + MENU_HOLD_MS - 1);
  CHECK(s.t.mode() == M_MENU);
  s.run(1);
  CHECK(s.t.mode() == M_SETTINGS);
  s.run(500);
  s.in.menuRaw = false;
  s.run(30);
  CHECK(s.t.mode() == M_SETTINGS);
  // brightness cells, sound cells
  s.tap(2);
  CHECK(s.t.bright() == 75);
  s.run(60);
  CHECK(s.shows("b 75") && s.tmBright == 5);
  s.tap(3);
  CHECK(s.t.bright() == 100);
  s.run(60);
  CHECK(s.shows("b100") && s.tmBright == 7);
  s.tap(0);
  CHECK(s.t.bright() == 25);
  s.tap(4);
  CHECK(!s.t.sound());
  s.tap(5);
  CHECK(s.t.sound());
  // cell 7 held 3 s resets the scores; a 2 s hold does not
  uint32_t hs[5] = {5, 6, 7, 8, 9};
  s.t.loadScores(hs);
  s.down(7);
  s.run(2000);
  s.up(7);
  s.run(30);
  CHECK(s.t.scores()[0] == 5);
  s.down(7);
  s.run(DEBOUNCE_N + MENU_HOLD_MS + 5);
  s.up(7);
  s.run(30);
  CHECK(s.t.scores()[0] == 0 && s.t.scores()[4] == 0);
  CHECK(s.t.takeSave() & SAVE_SCORES);
  // short menu press saves and returns
  s.in.menuRaw = true;
  s.run(100);
  s.in.menuRaw = false;
  s.run(30);
  CHECK(s.t.mode() == M_MENU && (s.t.takeSave() & SAVE_SETTINGS));
  // hold 3 s from inside a game also opens settings (game aborted)
  s.start(2);
  s.in.menuRaw = true;
  s.run(3100);
  s.in.menuRaw = false;
  s.run(30);
  CHECK(s.t.mode() == M_SETTINGS && s.t.game() == G_NONE);
}

static void testIdle() {
  Sim s(1000, 1);
  s.railUp();
  s.run(ATTRACT_MS - 500);
  CHECK(s.t.mode() == M_MENU);
  s.run(600);
  CHECK(s.t.mode() == M_ATTRACT);
  s.run(200);
  CHECK(s.litMask() == 0xFFFF);
  // a press wakes the menu and starts nothing
  s.tap(0);
  CHECK(s.t.mode() == M_MENU);
  s.run(SLEEP_MS - 1000);
  CHECK(s.t.mode() == M_ATTRACT);
  s.run(1100);
  CHECK(s.t.mode() == M_SLEEP);
  s.run(100);
  CHECK(s.litMask() == 0 && !s.tmOn);
  s.tap(3);
  CHECK(s.t.mode() == M_MENU);
  s.run(100);
  CHECK(s.tmOn && s.shows("GAME"));
  // rate limits held through the whole run (attract animates every 20 ms)
  CHECKD(s.minLedGap >= LED_MIN_GAP_MS && s.minDispGap >= DISP_MIN_GAP_MS, "gaps %u %u", (unsigned)s.minLedGap,
         (unsigned)s.minDispGap);
}

static void testRateLimitsAndChange() {
  Sim s(1000, 5);
  s.railUp();
  int n = s.ledSends, d = s.dispSends;
  s.run(5000);  // static menu: nothing new is sent
  CHECK(s.ledSends == n && s.dispSends == d);
  s.in.menuRaw = true;
  s.run(3500);
  s.in.menuRaw = false;
  s.down(7);  // settings cell 7 pulses every tick while held
  s.run(2000);
  s.up(7);
  s.run(50);
  CHECKD(s.ledSends - n > 100 && s.minLedGap >= 10, "sends %d gap %u", s.ledSends - n, (unsigned)s.minLedGap);
  CHECKD(s.ledSends - n <= 2100 / 10 + 5, "at most 100 Hz: %d", s.ledSends - n);
  // whack-a-mole seconds: display updates at most 20 Hz
  s.in.menuRaw = true;
  s.run(100);
  s.in.menuRaw = false;
  s.run(30);
  s.start(1);
  s.run(5000);
  CHECK(s.minDispGap >= 50);
}

static void testPauseOnRailLoss() {
  Sim s(1000, 17);
  s.railUp();
  s.start(1);
  s.run(2000);
  uint32_t left = s.t.g.wEnd - s.t.gameTime();
  int sends = s.ledSends + s.dispSends;
  s.in.vsensePinMv = 1500;  // switched off: 3.0 V
  s.run(300);
  uint32_t gt = s.t.gameTime();
  sends = s.ledSends + s.dispSends;
  s.run(5000);
  CHECK(s.t.gameTime() == gt && s.ledSends + s.dispSends == sends && s.tone == 0);
  s.tap(s.t.g.wCell);  // presses are ignored while paused
  CHECK(s.t.g.wScore == 0);
  CHECK(s.events.find("no 5 V rail (LEDs") != std::string::npos);
  CHECK(s.say("game 2").find("ERR") == 0);
  // back: all-off frame first, then the game goes on where it stopped
  int e0 = s.railEdges, l0 = s.ledSends;
  s.in.vsensePinMv = 2500;
  while (s.railEdges == e0) s.tick1();
  CHECK(s.ledSends == l0 + 1);
  bool z = true;
  for (int i = 0; i < WS_BYTES; i++) z = z && !s.leds[i];
  CHECK(z && s.t.mode() == M_GAME);
  uint32_t left2 = s.t.g.wEnd - s.t.gameTime();
  CHECKD(left2 + 50 <= left && left2 + 300 >= left, "left %u -> %u", (unsigned)left, (unsigned)left2);
  s.run(20);
  CHECK(s.lit(s.t.g.wCell));
}

static void testSound() {
  Sim s(1000, 1);
  s.railUp();
  s.start(1);
  CHECK(s.toneMax >= 200 && s.toneMax <= 4000 && s.toneMinNz >= 200);
  Sim q(1000, 1);
  q.railUp();
  CHECK(q.say("sound off") == "OK sound off");
  q.start(1);
  for (int i = 0; i < 30; i++) q.tap(q.t.g.wCell, 15);
  CHECK(q.toneMax == 0);
  CHECK(q.say("test buzzer").find("ERR sound is off") == 0);
  q.say("sound on");
  CHECK(q.say("test buzzer").find("OK") == 0);
  q.run(1300);
  CHECK(q.toneMax == 4000 && q.toneMinNz == 200 && q.t.mode() == M_MENU);
}

static void testTests() {
  Sim s(1000, 1);
  s.railUp();
  CHECK(s.say("test leds").find("OK") == 0);
  s.run(20);
  uint8_t c[3];
  s.colour(CHAIN[0], c);
  CHECK(c[0] == 127 && !c[1] && !c[2] && s.litMask() == (1u << CHAIN[0]));
  s.run(300 * 4);
  s.colour(CHAIN[1], c);
  CHECK(!c[0] && c[1] == 127 && !c[2] && s.litMask() == (1u << CHAIN[1]));
  s.run(300 * 11);  // step 15: chain position 5 (cell 6) red
  s.colour(CHAIN[5], c);
  CHECK(CHAIN[5] == 6 && c[0] == 127 && !c[1] && !c[2] && s.litMask() == (1u << 6));
  s.run(300 * 3 * 16 - 20 - 300 * 4 - 300 * 11 + 100);
  CHECK(s.t.mode() == M_MENU && s.events.find("test leds done") != std::string::npos);
  CHECK(s.say("test display").find("OK") == 0);
  s.run(60);
  CHECK(s.shows("8888", true));
  s.run(1000);
  CHECK(s.shows("8   "));
  s.run(1500);
  CHECK(s.shows("   8"));
  s.run(600);
  CHECK(s.t.mode() == M_MENU);
  CHECK(s.say("test buttons").find("OK") == 0);
  s.tap(6);
  CHECK(s.events.find("button cell 6 (row 1, column 2)") != std::string::npos);
  s.down(9);
  s.run(60);
  CHECK(s.litMask() == (1u << 9));
  s.up(9);
  s.run(29000);
  CHECK(s.t.mode() == M_TEST_BUTTONS);
  s.run(1100);
  CHECK(s.t.mode() == M_MENU && s.events.find("30 s idle") != std::string::npos);
  CHECK(s.say("test lamps").find("ERR test") == 0);
}

static void testConsole() {
  Sim s(1000, 1);
  s.railUp();
  CHECK(s.say("help").find("commands:") == 0);
  CHECK(s.say("state").find("state mode menu game none") == 0);
  CHECK(s.say("frobnicate").find("ERR unknown") == 0);
  CHECK(s.say("game 0").find("ERR") == 0 && s.say("game 6").find("ERR") == 0 && s.say("game x").find("ERR") == 0);
  CHECK(s.say("bright 30").find("ERR") == 0 && s.t.bright() == 50);
  CHECK(s.say("bright 75") == "OK bright 75" && s.t.bright() == 75 && (s.t.takeSave() & SAVE_SETTINGS));
  CHECK(s.say("sound maybe").find("ERR") == 0);
  CHECK(s.say("wifi eight888").find("OK") == 0);  // 8 characters
  CHECK(!strcmp(s.t.wifiPassword(), "eight888"));
  CHECK(s.t.takeSave() & SAVE_WIFI);
  CHECK(s.say("wifi 1234567").find("ERR") == 0 && !strcmp(s.t.wifiPassword(), "eight888"));  // 7 characters
  std::string p63(63, 'a'), p64(64, 'a');
  CHECK(s.say(("wifi " + p63).c_str()).find("OK") == 0 && strlen(s.t.wifiPassword()) == 63);
  CHECK(s.say(("wifi " + p64).c_str()).find("ERR") == 0 && strlen(s.t.wifiPassword()) == 63);
  CHECK(s.say("wifi two words").find("ERR") == 0);
  std::string st = s.say("state");
  CHECK(st.find("wifi on") != std::string::npos && st.find("aaaa") == std::string::npos);
  CHECK(std::string(s.t.api(s.now, "/api/state", "")).find("aaaa") == std::string::npos);
  CHECK(s.say("wifi off") == "OK wifi off" && s.t.wifiPassword()[0] == 0);
  // over-long line refused (the console buffer holds 96 characters)
  std::string longLine = "bright 25" + std::string(120, ' ');
  CHECK(s.say(longLine.c_str()) == "ERR line too long" && s.t.bright() == 75);
  std::string exact = "bright 25" + std::string(LINE_LEN - 9, 'x');
  CHECK(s.say(exact.c_str()).find("ERR bright") == 0);
  // CR+LF gives one reply; a lone LF works too
  for (const char* p = "state"; *p; p++) s.t.feed(s.now, *p);
  s.t.feed(s.now, '\n');
  CHECK(s.t.reply() != nullptr);
  s.t.clearReply();
  s.t.feed(s.now, '\n');
  CHECK(s.t.reply() == nullptr);
  CHECK(s.say("scores").find("scores whack 0 memory 0") == 0);
  CHECK(s.say("reset scores") == "OK scores reset" && (s.t.takeSave() & SAVE_SCORES));
  CHECK(s.say("game 3").find("OK starting duel") == 0 && s.t.mode() == M_COUNT);
  CHECK(s.say("stop") == "OK stopped" && s.t.mode() == M_MENU);
}

static void testApi() {
  Sim s(1000, 1);
  s.in.vsensePinMv = 1000;
  s.run(500);
  std::string r = s.t.api(s.now, "/api/start", "game=2");
  CHECK(r.find("\"reply\":\"ERR no 5 V rail") != std::string::npos && s.t.mode() == M_MENU);
  CHECK(r.find("\"rail\":false") != std::string::npos);
  s.in.vsensePinMv = 2500;
  s.run(400);
  r = s.t.api(s.now, "/api/start", "game=2");
  CHECK(r.find("\"reply\":\"OK starting memory\"") != std::string::npos && s.t.mode() == M_COUNT);
  CHECK(std::string(s.t.api(s.now, "/api/start", "game=9")).find("ERR game") != std::string::npos);
  CHECK(std::string(s.t.api(s.now, "/api/start", "")).find("ERR game") != std::string::npos);
  r = s.t.api(s.now, "/api/stop", "");
  CHECK(r.find("OK stopped") != std::string::npos && s.t.mode() == M_MENU);
  // set: every value is checked before any is applied
  CHECK(std::string(s.t.api(s.now, "/api/set", "bright=30")).find("ERR bright") != std::string::npos);
  CHECK(std::string(s.t.api(s.now, "/api/set", "bright=75&sound=2")).find("ERR sound") != std::string::npos);
  CHECK(s.t.bright() == 50 && s.t.sound());
  CHECK(std::string(s.t.api(s.now, "/api/set", "")).find("ERR nothing") != std::string::npos);
  r = s.t.api(s.now, "/api/set", "bright=100&sound=0");
  CHECK(r.find("\"reply\":\"OK\"") != std::string::npos && s.t.bright() == 100 && !s.t.sound());
  CHECK(r.find("\"bright\":100") != std::string::npos && r.find("\"sound\":false") != std::string::npos);
  CHECK(std::string(s.t.api(s.now, "/api/wifi", "pw=abcdefgh")).find("ERR unknown") != std::string::npos);
  CHECK(s.t.wifiPassword()[0] == 0);  // the web cannot set the password
  // state keys
  r = s.t.api(s.now, "/api/state", "");
  const char* keys[] = {"\"mode\":\"menu\"", "\"game\":\"none\"", "\"score\":", "\"p1\":", "\"p2\":", "\"left_s\":",
                        "\"level\":", "\"rail\":true", "\"rail_mv\":5000", "\"wifi\":false", "\"hs\":[0,0,0,0,0]"};
  for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) CHECKD(r.find(keys[i]) != std::string::npos, "%s", keys[i]);
  CHECK(r[0] == '{' && r[r.size() - 1] == '}');
  // during a whack-a-mole game: seconds left and score
  s.t.api(s.now, "/api/start", "game=1");
  s.run(3000 + 1000);
  s.tap(s.t.g.wCell);
  r = s.t.api(s.now, "/api/state", "");
  CHECK(r.find("\"mode\":\"game\"") != std::string::npos && r.find("\"score\":1") != std::string::npos &&
        r.find("\"left_s\":29") != std::string::npos);
  // query decoding
  char v[12];
  CHECK(queryArg("a=1&game=%33", "game", v, sizeof(v)) && !strcmp(v, "3"));
  CHECK(!queryArg("gamex=3", "game", v, sizeof(v)));
  CHECK(!queryArg("game=12345678901234", "game", v, sizeof(v)));
}

static void testSettingsLoad() {
  Table t;
  t.begin(0, 1);
  t.loadSettings(30, 2);
  CHECK(t.bright() == 50 && t.sound());
  t.loadSettings(75, 0);
  CHECK(t.bright() == 75 && !t.sound());
  t.loadSettings(100, 1);
  CHECK(t.bright() == 100 && t.sound());
  uint32_t hs[5] = {12, 65, 300, 4, 200000};
  t.loadScores(hs);
  CHECK(t.scores()[0] == 12 && t.scores()[1] == 0 && t.scores()[2] == 300 && t.scores()[4] == 0);
  t.loadWifi("short");
  CHECK(t.wifiPassword()[0] == 0);
  t.loadWifi("goodpass1");
  CHECK(!strcmp(t.wifiPassword(), "goodpass1"));
  t.loadWifi("bad pass word");
  CHECK(t.wifiPassword()[0] == 0);
}

static void testWrap() {
  Sim s(0xffffffffu - 20000, 4);
  s.railUp();
  s.start(1);
  uint32_t st = s.t.gameTime();
  int hits = 0;
  while (s.t.mode() == M_GAME) {
    s.tap(s.t.g.wCell, 15);
    hits++;
  }
  CHECK(s.now < 0x10000000u);  // the clock wrapped during the game
  CHECKD(s.t.g.rScore == hits - 1 || s.t.g.rScore == hits, "score %ld hits %d", (long)s.t.g.rScore, hits);
  CHECKD(s.t.gameTime() - st >= 30000 && s.t.gameTime() - st <= 30050, "%u", (unsigned)(s.t.gameTime() - st));
  // the game clock wraps during a whack-a-mole game, a memory timeout and a tug-of-war game
  Sim g(1000, 4, 0xffffffffu - 15000);
  g.railUp();
  g.start(1);
  uint32_t g0 = g.t.gameTime();
  g.tap(g.t.g.wCell);
  while (g.t.mode() == M_GAME) g.tick1();
  CHECKD(g.t.gameTime() - g0 == 30000 && g.t.g.rScore == 1, "whack %u score %ld", (unsigned)(g.t.gameTime() - g0),
         (long)g.t.g.rScore);
  CHECK(g.t.gameTime() < 0x80000000u);  // wrapped
  Sim mw(1000, 4, 0xffffffffu - 4200);
  mw.railUp();
  mw.start(2);
  while (mw.t.g.mPhase != 2) mw.tick1();
  uint32_t m0 = mw.t.gameTime();
  while (mw.t.mode() == M_GAME) mw.tick1();
  CHECKD(mw.t.gameTime() - m0 == 5000, "memory timeout %u", (unsigned)(mw.t.gameTime() - m0));
  Sim tw(1000, 4, 0xffffffffu - 40000);
  tw.railUp();
  tw.start(5);
  uint32_t t0 = tw.t.gameTime();
  while (tw.t.mode() == M_GAME) tw.tick1();
  CHECK(tw.t.gameTime() - t0 == 60000 && tw.t.g.rWinner == 0);
  // menu idle timers across the wrap
  Sim iw(1000, 4, 0xffffffffu - 30000);
  iw.railUp();
  iw.run(59000);
  CHECK(iw.t.mode() == M_MENU);
  iw.run(1500);
  CHECK(iw.t.mode() == M_ATTRACT);
  // menu hold across the wrap
  Sim m(0xffffffffu - 1500, 4);
  m.railUp();
  m.in.menuRaw = true;
  m.run(3100);
  m.in.menuRaw = false;
  m.run(30);
  CHECK(m.t.mode() == M_SETTINGS);
}

int main() {
  testChain();
  testDebouncer();
  testRail();
  testFont();
  testTm1637();
  testWs2812();
  testLimiter();
  testSafeBoot();
  testBootAndRail();
  testWhack();
  testWhackLowerNotSaved();
  testMemory();
  testDuel();
  testLights();
  testTug();
  testMenuAndSettings();
  testIdle();
  testRateLimitsAndChange();
  testPauseOnRailLoss();
  testSound();
  testTests();
  testConsole();
  testApi();
  testSettingsLoad();
  testWrap();
  printf("%d checks, %d failed\n", checks, fails);
  return fails ? 1 : 0;
}
