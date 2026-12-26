// LED button game table - all decisions, hardware-free (host-tested in firmware/host-tests/).
// Copyright (c) 2026 Hawkridge. MIT licence, see firmware/LICENSE.
//
// Written from docs/firmware-spec.md only. The sketch (.ino) samples the pins every 1 ms, calls Table::tick() and
// sends what Outputs asks for: a WS2812B frame (wsSymbols -> RMT), a TM1637 frame (tmFrame -> bit-bang), a buzzer
// tone. Time is passed in (millis), randomness comes from a seeded xorshift, so every game runs the same on a PC.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "pins.h"

namespace lbg {

// Pixel chain position k -> cell index (serpentine, spec "Pin map").
static const uint8_t CHAIN[N_CELLS] = {0, 1, 2, 3, 7, 6, 5, 4, 8, 9, 10, 11, 15, 14, 13, 12};

inline uint32_t xorshift(uint32_t& s) {
  if (!s) s = 0x9e3779b9u;
  s ^= s << 13;
  s ^= s >> 17;
  s ^= s << 5;
  return s;
}
inline uint32_t rnd(uint32_t& s, uint32_t n) { return n ? xorshift(s) % n : 0; }
inline bool reached(uint32_t now, uint32_t t) { return (int32_t)(now - t) >= 0; }  // millis() wrap safe

// ---------------------------------------------------------------- safe boot order (spec "Safe defaults" 1)
// H provides outLow(pin) (pinMode OUTPUT + LOW) and inPullup(pin). Called first in setup().
template <class H>
void safeBoot(H& h) {
  h.outLow(PIN_LED_DATA);
  h.outLow(PIN_TM_CLK);
  h.outLow(PIN_TM_DIO);
  h.outLow(PIN_BUZZER);
  for (int i = 0; i < N_CELLS; i++) h.inPullup(BTN_PINS[i]);
  h.inPullup(PIN_MENU);
}

// ---------------------------------------------------------------- debouncer
enum { EV_PRESS = 1, EV_RELEASE = 2, EV_HELD = 4 };

struct Debouncer {
  bool stable = false;  // debounced level, true = pressed (pin LOW)
  bool raw = false;     // last raw sample
  uint8_t count = 0;
  uint32_t since = 0;   // time the stable level was accepted
  bool heldDone = false;

  uint8_t update(uint32_t now, bool r) {
    uint8_t ev = 0;
    raw = r;
    if (r != stable) {
      if (++count >= DEBOUNCE_N) {
        stable = r;
        count = 0;
        since = now;
        heldDone = false;
        ev |= r ? EV_PRESS : EV_RELEASE;
      }
    } else {
      count = 0;
    }
    // held: still pressed by the raw level; a tap whose release is being debounced never becomes held
    if (stable && raw && !heldDone && now - since >= HELD_MS) {
      heldDone = true;
      ev |= EV_HELD;
    }
    return ev;
  }
  bool heldFor(uint32_t now, uint32_t ms) const { return stable && raw && now - since >= ms; }
};

// ---------------------------------------------------------------- 5 V rail sense
struct Rail {
  uint16_t buf[5] = {0, 0, 0, 0, 0};
  uint8_t n = 0, idx = 0;
  bool started = false;
  uint32_t next = 0;
  bool ok = false;
  uint16_t mv = 0;  // rail estimate (2 x median pin voltage)

  enum { NONE = 0, BECAME_OK = 1, LOST = 2 };
  int update(uint32_t now, uint16_t pinMv) {
    if (started && !reached(now, next)) return NONE;
    started = true;
    next = now + RAIL_SAMPLE_MS;
    buf[idx] = pinMv;
    idx = (uint8_t)((idx + 1) % 5);
    if (n < 5) n++;
    if (n < 5) return NONE;
    uint16_t s[5];
    memcpy(s, buf, sizeof(s));
    for (int i = 1; i < 5; i++)
      for (int j = i; j > 0 && s[j - 1] > s[j]; j--) {
        uint16_t t = s[j];
        s[j] = s[j - 1];
        s[j - 1] = t;
      }
    uint32_t r = 2u * s[2];
    mv = (uint16_t)(r > 65535u ? 65535u : r);
    if (!ok && mv >= RAIL_OK_MV) {
      ok = true;
      return BECAME_OK;
    }
    if (ok && mv < RAIL_LOST_MV) {
      ok = false;
      return LOST;
    }
    return NONE;
  }
};

// ---------------------------------------------------------------- TM1637 (write-only through the 74AHCT125)
// Segment bits: a=0x01 b=0x02 c=0x04 d=0x08 e=0x10 f=0x20 g=0x40, colon = 0x80 on digit 1.
inline uint8_t glyph(char c) {
  switch (c) {
    case '0': return 0x3F;
    case '1': return 0x06;
    case '2': return 0x5B;
    case '3': return 0x4F;
    case '4': return 0x66;
    case '5': case 'S': return 0x6D;
    case '6': return 0x7D;
    case '7': return 0x07;
    case '8': return 0x7F;
    case '9': return 0x6F;
    case 'A': return 0x77;
    case 'b': return 0x7C;
    case 'C': return 0x39;
    case 'd': return 0x5E;
    case 'E': return 0x79;
    case 'F': return 0x71;
    case 'G': return 0x3D;
    case 'H': return 0x76;
    case 'L': return 0x38;
    case 'M': return 0x37;  // seven segments have no M: an upside-down U stands in ("GAME")
    case 'P': return 0x73;
    case 'r': return 0x50;
    case 't': return 0x78;
    case 'U': return 0x3E;
    case 'n': return 0x54;
    case 'o': return 0x5C;
    case '-': return 0x40;
    default: return 0x00;  // blank and anything not in the font
  }
}

// Four characters (shorter strings are padded with blanks), colon on digit 1.
inline void textSeg(const char* t, bool colon, uint8_t seg[4]) {
  bool end = false;
  for (int i = 0; i < 4; i++) {
    if (!end && !t[i]) end = true;
    seg[i] = end ? 0 : glyph(t[i]);
  }
  if (colon) seg[1] |= 0x80;
}

struct TmStep {
  uint8_t clk, dio;
};
static const int TM_MAX_STEPS = 320;

// Each step changes exactly one line; the sketch writes it and waits TM_HALF_US. Lines idle HIGH between frames.
struct TmBuilder {
  TmStep* o;
  int n;
  uint8_t clk, dio;
  void push() {
    if (n < TM_MAX_STEPS) {
      o[n].clk = clk;
      o[n].dio = dio;
      n++;
    }
  }
  void setClk(uint8_t c) {
    if (c != clk) { clk = c; push(); }
  }
  void setDio(uint8_t d) {
    if (d != dio) { dio = d; push(); }
  }
  void start() {  // DIO falls while CLK is high
    setClk(1);
    setDio(1);
    setDio(0);
  }
  void byte(uint8_t b) {
    for (int i = 0; i < 8; i++) {  // LSB first, data changes only while CLK is low
      setClk(0);
      setDio((uint8_t)((b >> i) & 1));
      setClk(1);
    }
    setClk(0);  // ninth (ACK) clock with DIO driven LOW by us; the chip's ACK is never read (one-way buffer)
    setDio(0);  // ACK slot: DIO LOW
    setClk(1);
  }
  void stop() {  // DIO rises while CLK is high
    setClk(0);
    setDio(0);
    setClk(1);
    setDio(1);
  }
};

// One display update: data command 0x40 (auto address), address 0xC0 + 4 digits, display control 0x88 | bright
// (0x80 = display off). Returns the number of steps.
inline int tmFrame(const uint8_t seg[4], uint8_t bright, bool on, TmStep* out) {
  TmBuilder b = {out, 0, 1, 1};
  b.start();
  b.byte(0x40);
  b.stop();
  b.start();
  b.byte(0xC0);
  for (int i = 0; i < 4; i++) b.byte(seg[i]);
  b.stop();
  b.start();
  b.byte(on ? (uint8_t)(0x88 | (bright & 7)) : (uint8_t)0x80);
  b.stop();
  return b.n;
}

// ---------------------------------------------------------------- WS2812B frame
struct Sym {
  uint16_t d0;
  uint8_t l0;
  uint16_t d1;
  uint8_t l1;
};
static const int WS_BYTES = N_CELLS * 3;
static const int WS_SYMS = WS_BYTES * 8 + 1;

// Bytes in chain order, MSB first, then one reset symbol (low for WS_RESET_TICKS).
inline int wsSymbols(const uint8_t* bytes, int n, Sym* out) {
  int k = 0;
  for (int i = 0; i < n; i++)
    for (int b = 7; b >= 0; b--) {
      bool one = (bytes[i] >> b) & 1;
      out[k].d0 = one ? WS_T1H : WS_T0H;
      out[k].l0 = 1;
      out[k].d1 = one ? WS_T1L : WS_T0L;
      out[k].l1 = 0;
      k++;
    }
  out[k].d0 = WS_RESET_TICKS / 2;
  out[k].l0 = 0;
  out[k].d1 = WS_RESET_TICKS / 2;
  out[k].l1 = 0;
  return k + 1;
}

inline void applyBrightness(uint8_t (*px)[3], int n, uint8_t pct) {
  for (int i = 0; i < n; i++)
    for (int c = 0; c < 3; c++) px[i][c] = (uint8_t)((uint32_t)px[i][c] * pct / 100u);
}

inline uint32_t estimateMa(const uint8_t (*px)[3], int n) {
  uint32_t sum = 0;
  for (int i = 0; i < n; i++) sum += (uint32_t)px[i][0] + px[i][1] + px[i][2];
  return sum * LED_MA_PER_CH / 255u;
}

// Scale every channel by the same factor so the estimate stays <= maxMa.
inline void limitCurrent(uint8_t (*px)[3], int n, uint32_t maxMa) {
  uint32_t est = estimateMa(px, n);
  if (est <= maxMa) return;
  for (int i = 0; i < n; i++)
    for (int c = 0; c < 3; c++) px[i][c] = (uint8_t)((uint32_t)px[i][c] * maxMa / est);
}

// Cell colours -> chain-ordered GRB bytes.
inline void encodeChain(const uint8_t (*cells)[3], uint8_t* out) {
  for (int k = 0; k < N_CELLS; k++) {
    const uint8_t* c = cells[CHAIN[k]];
    out[3 * k] = c[1];
    out[3 * k + 1] = c[0];
    out[3 * k + 2] = c[2];
  }
}

// ---------------------------------------------------------------- parsing helpers
inline bool parseInt(const char* s, int32_t& v) {
  if (!s || !*s) return false;
  char* e = nullptr;
  long x = strtol(s, &e, 10);
  if (*e || x < -1000000L || x > 1000000L) return false;
  v = (int32_t)x;
  return true;
}

inline bool isxdigitc(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }

// key=value from a query string ("game=2&x=1"); %XX decoded.
inline bool queryArg(const char* q, const char* key, char* out, size_t len) {
  size_t kl = strlen(key);
  const char* p = q;
  while (p && *p) {
    if (!strncmp(p, key, kl) && p[kl] == '=') {
      p += kl + 1;
      size_t o = 0;
      while (*p && *p != '&' && o + 1 < len) {
        char c = *p++;
        if (c == '%' && isxdigitc(p[0]) && isxdigitc(p[1])) {
          char h[3] = {p[0], p[1], 0};
          c = (char)strtol(h, nullptr, 16);
          p += 2;
        } else if (c == '+') {
          c = ' ';
        }
        out[o++] = c;
      }
      out[o] = 0;
      return !*p || *p == '&';  // false if truncated
    }
    p = strchr(p, '&');
    if (p) p++;
  }
  return false;
}

inline bool validBright(int32_t b) { return b == 25 || b == 50 || b == 75 || b == 100; }
inline bool validPassword(const char* p) {
  size_t n = strlen(p);
  if ((int)n < PW_MIN || (int)n > PW_MAX) return false;
  for (size_t i = 0; i < n; i++)
    if (p[i] <= ' ' || p[i] > '~') return false;  // printable, no spaces
  return true;
}

// ---------------------------------------------------------------- the table
enum Mode {
  M_MENU,
  M_ATTRACT,
  M_SLEEP,
  M_COUNT,
  M_GAME,
  M_RESULT,
  M_SETTINGS,
  M_TEST_LEDS,
  M_TEST_BUTTONS,
  M_TEST_DISPLAY,
  M_TEST_BUZZER
};
enum Game { G_NONE = 0, G_WHACK = 1, G_MEMORY = 2, G_DUEL = 3, G_LIGHTS = 4, G_TUG = 5 };
static const char* const MODE_NAMES[] = {"menu",     "attract",   "sleep",        "countdown",    "game",       "result",
                                         "settings", "test_leds", "test_buttons", "test_display", "test_buzzer"};
static const char* const GAME_NAMES[] = {"none", "whack", "memory", "duel", "lightsout", "tug"};
static const uint8_t GAME_COL[6][3] = {{0, 0, 0}, {255, 0, 0}, {0, 0, 255}, {255, 96, 0}, {255, 255, 255}, {0, 255, 0}};
enum { SAVE_SETTINGS = 1, SAVE_SCORES = 2, SAVE_WIFI = 4 };
static const uint16_t HALF_P1 = 0x00FF, HALF_P2 = 0xFF00;  // rows 0-1 / rows 2-3

struct Inputs {
  uint16_t raw = 0;        // bit = cell, 1 = pressed (pin LOW)
  bool menuRaw = false;    // menu button pressed
  uint16_t vsensePinMv = 0;
};

struct Outputs {
  bool railOk = false;
  bool railEdge = false;  // the rail became OK this tick: start the LED driver, lines idle, then this all-off frame
  bool sendLeds = false;
  uint8_t leds[WS_BYTES] = {0};  // chain order, GRB, brightness and current cap applied
  bool sendDisplay = false;
  uint8_t seg[4] = {0, 0, 0, 0};
  uint8_t tmBright = 0;
  bool tmOn = false;
  uint16_t toneHz = 0;  // 0 = buzzer not driven
};

struct Note {
  uint16_t hz, ms;
};

class Table {
 public:
  // ---- game state (public for the host tests)
  struct G {
    // whack
    uint8_t wCell = 0;
    int32_t wScore = 0;
    uint16_t wWin = WHACK_WIN_START;
    uint32_t wUntil = 0, wEnd = 0;
    // memory
    uint8_t seq[MEM_MAX];
    int mLen = 0, mIdx = 0;
    uint8_t mPhase = 0;  // 0 pause, 1 show, 2 input
    uint32_t mAt = 0;
    uint16_t mOn = MEM_ON_START;
    int mShow = 0;
    bool mLitOn = false;
    int mFb = -1;
    uint32_t mFbUntil = 0;
    // duel
    uint8_t p1 = 0, p2 = 0;
    uint8_t dPhase = 0;  // 0 wait, 1 lit, 2 round end
    uint32_t dAt = 0, dLitAt = 0;
    uint8_t dCell = 0, dLast = 0;  // dLast: 1 / 2 = point to that player
    uint32_t dWaitMs = 0;
    // lights out
    uint16_t lBits = 0, lStart = 0, lPressed = 0;
    uint32_t lRetries = 0;  // starts thrown away because the presses cancelled out
    int lLevel = 1;
    uint16_t lMoves = 0;
    bool lSolved = false;
    uint32_t lAt = 0;
    // tug
    uint8_t t1 = 0, t2 = 8;
    int32_t h1 = 0, h2 = 0;
    uint32_t tEnd = 0;
    // result
    int32_t rScore = 0;
    uint8_t rWinner = 0;  // 0 draw / 1P, 1, 2
    uint32_t rAt = 0;
  } g;

  // gameClock: start value of the game clock (0 on the board; the host tests start it near the 32-bit wrap)
  void begin(uint32_t now, uint32_t seed, uint32_t gameClock = 0) {
    seed_ = seed ? seed : 1;
    lastNow_ = now;
    gt_ = gameClock;
    mode_ = M_MENU;
    game_ = G_NONE;
    lastAct_ = gt_;
  }

  // ---- NVS (validated; invalid values keep the defaults)
  void loadSettings(int32_t bright, int32_t sound) {
    if (validBright(bright)) bright_ = (uint8_t)bright;
    if (sound == 0 || sound == 1) sound_ = sound == 1;
  }
  void loadScores(const uint32_t hs[5]) {
    for (int i = 0; i < 5; i++) hs_[i] = hs[i] > 100000u ? 0 : hs[i];
    if (hs_[1] > (uint32_t)MEM_MAX) hs_[1] = 0;
  }
  void loadWifi(const char* pw) {
    memset(pw_, 0, sizeof(pw_));
    if (pw && validPassword(pw)) strncpy(pw_, pw, sizeof(pw_) - 1);
  }
  uint8_t bright() const { return bright_; }
  bool sound() const { return sound_; }
  const uint32_t* scores() const { return hs_; }
  const char* wifiPassword() const { return pw_; }
  uint8_t takeSave() {
    uint8_t b = save_;
    save_ = 0;
    return b;
  }
  Mode mode() const { return mode_; }
  Game game() const { return game_; }
  bool railOk() const { return rail_.ok; }
  uint16_t railMv() const { return rail_.mv; }
  uint32_t gameTime() const { return gt_; }
  void lightsNew(int level) {  // host-test hook: generate one lights-out start
    g.lLevel = level;
    lightsLevel();
  }

  // ---- events for the console (one or more lines)
  const char* event() const { return evLen_ ? ev_ : nullptr; }
  void clearEvent() {
    evLen_ = 0;
    ev_[0] = 0;
  }
  const char* reply() const { return replyReady_ ? reply_ : nullptr; }
  void clearReply() { replyReady_ = false; }

  // ---- one 1 ms step
  const Outputs& tick(uint32_t now, const Inputs& in) {
    uint32_t dt = now - lastNow_;
    lastNow_ = now;
    out_.railEdge = false;
    out_.sendLeds = false;
    out_.sendDisplay = false;

    int re = rail_.update(now, in.vsensePinMv);
    if (re == Rail::LOST) addEvent("no 5 V rail (LEDs, display and games paused)");
    if (!rail_.ok && !noRailSaid_ && rail_.n >= 5) {
      noRailSaid_ = true;
      if (re != Rail::LOST) addEvent("no 5 V rail");
    }
    if (re == Rail::BECAME_OK) {
      noRailSaid_ = false;
      addEvent("5 V rail ok");
    }

    // buttons (sampled every tick even while paused, so the debouncer stays current)
    uint16_t pm = 0, rm = 0;
    for (int i = 0; i < N_CELLS; i++) {
      uint8_t e = btn_[i].update(now, (in.raw >> i) & 1);
      if (e & EV_PRESS) pm |= (uint16_t)(1u << i);
      if (e & EV_RELEASE) rm |= (uint16_t)(1u << i);
    }
    uint8_t me = menu_.update(now, in.menuRaw);

    if (!rail_.ok) {  // pins held LOW by the sketch; nothing is sent, the game clock stops
      out_.railOk = false;
      out_.toneHz = 0;
      if (me & EV_PRESS) menuHoldDone_ = false;
      if (me & EV_RELEASE) menuHoldDone_ = true;  // a press that began without the rail does nothing
      return out_;
    }
    gt_ += dt;

    // menu button: short press on release, hold 3 s = settings
    bool menuShort = false;
    if (me & EV_PRESS) menuHoldDone_ = false;
    if (menu_.heldFor(now, MENU_HOLD_MS) && !menuHoldDone_) {
      menuHoldDone_ = true;
      activity();
      enterSettings();
    }
    if (me & EV_RELEASE) {
      if (!menuHoldDone_) menuShort = true;
      menuHoldDone_ = true;
    }
    if (menuShort) {
      activity();
      onMenuShort();
    }
    if (pm) activity();
    step(now, pm, rm);
    updateTone();

    out_.railOk = true;
    if (re == Rail::BECAME_OK) {  // all-off frame and blank display before anything else
      out_.railEdge = true;
      memset(out_.leds, 0, sizeof(out_.leds));
      memset(out_.seg, 0, sizeof(out_.seg));
      out_.tmOn = true;
      out_.tmBright = tmBright();
      out_.sendLeds = out_.sendDisplay = true;
      memcpy(sentLeds_, out_.leds, sizeof(sentLeds_));
      memcpy(sentSeg_, out_.seg, sizeof(sentSeg_));
      sentOn_ = true;
      sentBright_ = out_.tmBright;
      ledAt_ = dispAt_ = now;
      return out_;
    }
    uint8_t cells[N_CELLS][3];
    memset(cells, 0, sizeof(cells));
    char text[5] = "    ";
    bool colon = false, dispOn = true;
    render(cells, text, colon, dispOn);
    applyBrightness(cells, N_CELLS, bright_);
    limitCurrent(cells, N_CELLS, LED_MAX_MA);
    uint8_t frame[WS_BYTES];
    encodeChain(cells, frame);
    if (memcmp(frame, sentLeds_, sizeof(frame)) && now - ledAt_ >= LED_MIN_GAP_MS) {
      memcpy(out_.leds, frame, sizeof(frame));
      memcpy(sentLeds_, frame, sizeof(frame));
      out_.sendLeds = true;
      ledAt_ = now;
    }
    uint8_t seg[4];
    textSeg(text, colon, seg);
    uint8_t tb = tmBright();
    if ((memcmp(seg, sentSeg_, 4) || dispOn != sentOn_ || tb != sentBright_) && now - dispAt_ >= DISP_MIN_GAP_MS) {
      memcpy(out_.seg, seg, 4);
      memcpy(sentSeg_, seg, 4);
      out_.tmOn = sentOn_ = dispOn;
      out_.tmBright = sentBright_ = tb;
      out_.sendDisplay = true;
      dispAt_ = now;
    }
    return out_;
  }

  // ---- console
  void feed(uint32_t now, char c) {
    if (c == '\r' || c == '\n') {
      if (lineOver_) {
        setReply("ERR line too long");
        replyReady_ = true;
      } else if (lineLen_) {
        line_[lineLen_] = 0;
        command(now, line_);
        replyReady_ = true;
      }
      memset(line_, 0, sizeof(line_));  // the line may hold the Wi-Fi password
      lineLen_ = 0;
      lineOver_ = false;
      return;
    }
    if (lineOver_) return;
    if (lineLen_ >= LINE_LEN) {
      lineOver_ = true;
      memset(line_, 0, sizeof(line_));
      lineLen_ = 0;
      return;
    }
    line_[lineLen_++] = c;
  }

  // One command line (console). Returns the reply text.
  const char* command(uint32_t now, const char* line) {
    (void)now;
    activity();
    char w1[16] = "", w2[80] = "";
    const char* sp = strchr(line, ' ');
    size_t l1 = sp ? (size_t)(sp - line) : strlen(line);
    if (l1 >= sizeof(w1)) return setReply("ERR unknown command (type help)");
    memcpy(w1, line, l1);
    w1[l1] = 0;
    if (sp) {
      strncpy(w2, sp + 1, sizeof(w2) - 1);
      w2[sizeof(w2) - 1] = 0;
    }
    if (!strcmp(w1, "help") && !sp)
      return setReply(
          "commands: help, state, test leds|buttons|display|buzzer, game <1-5>, stop, bright <25|50|75|100>, "
          "sound on|off, wifi <password>|off, scores, reset scores");
    if (!strcmp(w1, "state") && !sp) return stateLine();
    if (!strcmp(w1, "test")) return testCmd(w2);
    if (!strcmp(w1, "game")) {
      int32_t n;
      if (!parseInt(w2, n) || n < 1 || n > 5) return setReply("ERR game 1-5");
      return startGame((Game)n);
    }
    if (!strcmp(w1, "stop") && !sp) return stop();
    if (!strcmp(w1, "bright")) {
      int32_t b;
      if (!parseInt(w2, b) || !validBright(b)) return setReply("ERR bright 25|50|75|100");
      bright_ = (uint8_t)b;
      save_ |= SAVE_SETTINGS;
      snprintf(reply_, sizeof(reply_), "OK bright %d", (int)bright_);
      return reply_;
    }
    if (!strcmp(w1, "sound")) {
      if (!strcmp(w2, "on")) sound_ = true;
      else if (!strcmp(w2, "off")) sound_ = false;
      else return setReply("ERR sound on|off");
      save_ |= SAVE_SETTINGS;
      return setReply(sound_ ? "OK sound on" : "OK sound off");
    }
    if (!strcmp(w1, "wifi")) {
      if (!strcmp(w2, "off")) {
        memset(pw_, 0, sizeof(pw_));
        save_ |= SAVE_WIFI;
        memset(w2, 0, sizeof(w2));
        return setReply("OK wifi off");
      }
      if (!validPassword(w2)) {
        memset(w2, 0, sizeof(w2));
        return setReply("ERR password 8-63 printable characters, no spaces");
      }
      memset(pw_, 0, sizeof(pw_));
      strncpy(pw_, w2, sizeof(pw_) - 1);
      memset(w2, 0, sizeof(w2));
      save_ |= SAVE_WIFI;
      return setReply("OK wifi password saved, access point starting");
    }
    if (!strcmp(w1, "scores") && !sp) {
      snprintf(reply_, sizeof(reply_), "scores whack %lu memory %lu duel_best_ms %lu lightsout_level %lu tug_hits %lu",
               (unsigned long)hs_[0], (unsigned long)hs_[1], (unsigned long)hs_[2], (unsigned long)hs_[3],
               (unsigned long)hs_[4]);
      return reply_;
    }
    if (!strcmp(w1, "reset") && !strcmp(w2, "scores")) {
      resetScores();
      return setReply("OK scores reset");
    }
    return setReply("ERR unknown command (type help)");
  }

  // ---- web API (paths and queries as the board's WebServer sees them)
  const char* api(uint32_t now, const char* path, const char* query) {
    const char* r = "OK";
    char v[12];
    if (!strcmp(path, "/api/state")) {
      r = "OK";
    } else if (!strcmp(path, "/api/start")) {
      int32_t n;
      if (!queryArg(query, "game", v, sizeof(v)) || !parseInt(v, n) || n < 1 || n > 5) r = setReply("ERR game 1-5");
      else r = startGame((Game)n);
    } else if (!strcmp(path, "/api/stop")) {
      r = stop();
    } else if (!strcmp(path, "/api/set")) {
      int32_t b = -1, s = -1;
      bool hb = queryArg(query, "bright", v, sizeof(v));
      if (hb && (!parseInt(v, b) || !validBright(b))) {
        r = setReply("ERR bright 25|50|75|100");
      } else {
        bool hs = queryArg(query, "sound", v, sizeof(v));
        if (hs && (!parseInt(v, s) || (s != 0 && s != 1))) {
          r = setReply("ERR sound 0|1");
        } else if (!hb && !hs) {
          r = setReply("ERR nothing to set");
        } else {  // both checked before either is applied
          if (hb) bright_ = (uint8_t)b;
          if (hs) sound_ = s == 1;
          save_ |= SAVE_SETTINGS;
          activity();
          r = setReply("OK");
        }
      }
    } else {
      r = setReply("ERR unknown");
    }
    (void)now;
    return stateJson(r);
  }

 private:
  Outputs out_;
  Rail rail_;
  Debouncer btn_[N_CELLS];
  Debouncer menu_;
  bool menuHoldDone_ = true;
  bool noRailSaid_ = false;
  uint32_t seed_ = 1;
  uint32_t lastNow_ = 0, gt_ = 0;
  Mode mode_ = M_MENU;
  Game game_ = G_NONE;
  uint32_t modeAt_ = 0, lastAct_ = 0;
  uint8_t bright_ = BRIGHT_DEF;
  bool sound_ = true;
  uint32_t hs_[5] = {0, 0, 0, 0, 0};
  char pw_[PW_MAX + 1] = {0};
  uint8_t save_ = 0;
  // countdown
  Game countGame_ = G_NONE;
  uint32_t countBeeps_ = 0;
  // settings
  int setHold_ = -1;
  bool setHoldDone_ = false;
  // tests
  int testStep_ = 0;
  uint32_t testAt_ = 0;
  uint16_t testLit_ = 0;
  // frames
  uint8_t sentLeds_[WS_BYTES] = {0};
  uint8_t sentSeg_[4] = {0, 0, 0, 0};
  bool sentOn_ = true;
  uint8_t sentBright_ = 0;
  uint32_t ledAt_ = 0, dispAt_ = 0;
  // tone queue
  Note q_[8];
  int qn_ = 0, qi_ = 0;
  uint32_t noteEnd_ = 0;
  bool noteRunning_ = false;
  uint16_t curHz_ = 0;
  // console
  char line_[LINE_LEN + 1] = {0};
  int lineLen_ = 0;
  bool lineOver_ = false;
  char reply_[512] = {0};
  bool replyReady_ = false;
  char ev_[600] = {0};
  int evLen_ = 0;
  char json_[700] = {0};

  const char* setReply(const char* s) {
    strncpy(reply_, s, sizeof(reply_) - 1);
    reply_[sizeof(reply_) - 1] = 0;
    return reply_;
  }
  void addEvent(const char* s) {
    int l = (int)strlen(s);
    if (evLen_ + l + 2 >= (int)sizeof(ev_)) return;
    if (evLen_) ev_[evLen_++] = '\n';
    memcpy(ev_ + evLen_, s, (size_t)l);
    evLen_ += l;
    ev_[evLen_] = 0;
  }
  void activity() { lastAct_ = gt_; }
  uint8_t tmBright() const { return (uint8_t)(bright_ / 25 * 2 - 1); }  // 25/50/75/100 % -> 1/3/5/7

  void setMode(Mode m) {
    mode_ = m;
    modeAt_ = gt_;
  }

  // ---- sound
  void play(const Note* n, int count) {
    qn_ = count > 8 ? 8 : count;
    for (int i = 0; i < qn_; i++) {
      q_[i] = n[i];
      if (q_[i].hz && q_[i].hz < TONE_MIN_HZ) q_[i].hz = TONE_MIN_HZ;
      if (q_[i].hz > TONE_MAX_HZ) q_[i].hz = TONE_MAX_HZ;
    }
    qi_ = 0;
    noteRunning_ = false;
  }
  void beep(uint16_t hz, uint16_t ms) {
    Note n = {hz, ms};
    play(&n, 1);
  }
  void updateTone() {
    if (noteRunning_ && reached(gt_, noteEnd_)) {
      noteRunning_ = false;
      qi_++;
    }
    if (!noteRunning_ && qi_ < qn_) {
      noteRunning_ = true;
      noteEnd_ = gt_ + q_[qi_].ms;
    }
    curHz_ = noteRunning_ ? q_[qi_].hz : 0;
    out_.toneHz = sound_ ? curHz_ : 0;  // sound off: the buzzer pin is never driven
  }

  // ---- mode changes
  void toMenu() {
    game_ = G_NONE;
    setMode(M_MENU);
    activity();
  }
  void enterSettings() {
    game_ = G_NONE;
    setHold_ = -1;
    setMode(M_SETTINGS);
    beep(1200, 80);
  }
  void onMenuShort() {
    if (mode_ == M_SETTINGS) {
      save_ |= SAVE_SETTINGS;
      addEvent("settings saved");
    } else if (mode_ == M_GAME || mode_ == M_COUNT) {
      addEvent("game aborted, score not saved");
    }
    toMenu();
  }
  const char* stop() {
    if (mode_ == M_GAME || mode_ == M_COUNT) addEvent("game aborted, score not saved");
    if (mode_ == M_SETTINGS) save_ |= SAVE_SETTINGS;
    toMenu();
    return setReply("OK stopped");
  }
  const char* startGame(Game gm) {
    if (!rail_.ok) return setReply("ERR no 5 V rail (switch on the adapter)");  // no start without the LEDs
    countGame_ = gm;
    countBeeps_ = 0;
    game_ = gm;
    setMode(M_COUNT);
    activity();
    beep(800, 120);
    snprintf(reply_, sizeof(reply_), "OK starting %s", GAME_NAMES[gm]);
    return reply_;
  }
  const char* testCmd(const char* what) {
    if (strcmp(what, "buttons") && strcmp(what, "leds") && strcmp(what, "display") && strcmp(what, "buzzer"))
      return setReply("ERR test leds|buttons|display|buzzer");
    if (!strcmp(what, "buttons")) {
      testLit_ = 0;
      testAt_ = gt_;
      game_ = G_NONE;
      setMode(M_TEST_BUTTONS);
      return setReply("OK test buttons: press each button (menu button or stop ends, 30 s idle ends)");
    }
    if (!rail_.ok) return setReply("ERR no 5 V rail (switch on the adapter)");
    game_ = G_NONE;
    testStep_ = 0;
    testAt_ = gt_;
    if (!strcmp(what, "leds")) {
      setMode(M_TEST_LEDS);
      return setReply("OK test leds: each pixel red, green, blue in chain order");
    }
    if (!strcmp(what, "buzzer")) {
      if (!sound_) return setReply("ERR sound is off (sound on)");
      setMode(M_TEST_BUZZER);
      Note n[3] = {{TONE_MIN_HZ, 400}, {1000, 400}, {TONE_MAX_HZ, 400}};
      play(n, 3);
      return setReply("OK test buzzer: 200, 1000, 4000 Hz");
    }
    setMode(M_TEST_DISPLAY);
    return setReply("OK test display: 88:88, then each digit");
  }
  void resetScores() {
    memset(hs_, 0, sizeof(hs_));
    save_ |= SAVE_SCORES;
    addEvent("high scores reset");
  }

  void endGame(int32_t score, uint8_t winner) {
    g.rScore = score;
    g.rWinner = winner;
    g.rAt = gt_;
    setMode(M_RESULT);
    Note n[3] = {{1000, 120}, {1300, 120}, {1700, 250}};
    play(n, 3);
    char b[96];
    if (game_ == G_DUEL || game_ == G_TUG) {
      if (winner) snprintf(b, sizeof(b), "%s over: player %d wins (%ld)", GAME_NAMES[game_], winner, (long)score);
      else snprintf(b, sizeof(b), "%s over: draw", GAME_NAMES[game_]);
    } else {
      snprintf(b, sizeof(b), "%s over: score %ld", GAME_NAMES[game_], (long)score);
    }
    addEvent(b);
  }
  void highScore(int idx, uint32_t v, bool lowerIsBetter) {
    bool better = lowerIsBetter ? (v > 0 && (hs_[idx] == 0 || v < hs_[idx])) : v > hs_[idx];
    if (!better) return;
    hs_[idx] = v;
    save_ |= SAVE_SCORES;
    char b[64];
    snprintf(b, sizeof(b), "new high score %s %lu", GAME_NAMES[idx + 1], (unsigned long)v);
    addEvent(b);
  }

  // ---- games
  void startPlay(Game gm) {
    game_ = gm;
    setMode(M_GAME);
    switch (gm) {
      case G_WHACK:
        g.wScore = 0;
        g.wWin = WHACK_WIN_START;
        g.wEnd = gt_ + WHACK_GAME_MS;
        g.wCell = (uint8_t)rnd(seed_, N_CELLS);
        g.wUntil = gt_ + g.wWin;
        break;
      case G_MEMORY:
        g.mLen = 0;
        memAdd();
        break;
      case G_DUEL:
        g.p1 = g.p2 = 0;
        duelRound();
        break;
      case G_LIGHTS:
        g.lLevel = 1;
        lightsLevel();
        break;
      case G_TUG:
        g.h1 = g.h2 = 0;
        g.t1 = (uint8_t)rnd(seed_, 8);
        g.t2 = (uint8_t)(8 + rnd(seed_, 8));
        g.tEnd = gt_ + TUG_GAME_MS;
        break;
      default:
        toMenu();
    }
  }

  void whackMole() {
    uint8_t c;
    do c = (uint8_t)rnd(seed_, N_CELLS);
    while (c == g.wCell);  // never the same cell twice in a row
    g.wCell = c;
    g.wUntil = gt_ + g.wWin;
  }
  void whackStep(uint16_t pm) {
    if (reached(gt_, g.wEnd)) {
      endGame(g.wScore, 0);
      highScore(0, (uint32_t)g.wScore, false);
      return;
    }
    for (int i = 0; i < N_CELLS; i++) {
      if (!(pm & (1u << i))) continue;
      if (i == g.wCell) {
        g.wScore++;
        uint32_t w = (uint32_t)g.wWin * WHACK_SHRINK_PCT / 100u;
        g.wWin = (uint16_t)(w < WHACK_WIN_MIN ? WHACK_WIN_MIN : w);
        beep(1500, 60);
        whackMole();
      } else {
        if (g.wScore > 0) g.wScore--;
        beep(250, 120);
      }
    }
    if (reached(gt_, g.wUntil)) whackMole();  // missed: no point, window unchanged
  }

  void memAdd() {
    g.seq[g.mLen++] = (uint8_t)rnd(seed_, N_CELLS);
    uint32_t on = MEM_ON_START;
    for (int i = 1; i < g.mLen; i++) on = on * MEM_FASTER_PCT / 100u;
    g.mOn = (uint16_t)(on < MEM_ON_MIN ? MEM_ON_MIN : on);
    g.mPhase = 0;
    g.mAt = gt_ + MEM_PAUSE_MS;
    g.mShow = 0;
    g.mLitOn = false;
    g.mIdx = 0;
  }
  static uint16_t memTone(int cell) { return (uint16_t)(400 + 100 * cell); }
  void memLight() {
    g.mLitOn = true;
    g.mAt = gt_ + g.mOn;
    beep(memTone(g.seq[g.mShow]), 120);
  }
  void memStep(uint16_t pm) {
    if (g.mPhase == 0) {
      if (reached(gt_, g.mAt)) {
        g.mPhase = 1;
        g.mShow = 0;
        memLight();
      }
      return;  // presses ignored while the sequence is shown
    }
    if (g.mPhase == 1) {
      if (reached(gt_, g.mAt)) {
        if (g.mLitOn) {
          g.mLitOn = false;
          g.mAt = gt_ + MEM_GAP_MS;
        } else if (++g.mShow < g.mLen) {
          memLight();
        } else {
          g.mPhase = 2;
          g.mIdx = 0;
          g.mAt = gt_;  // 5 s per press from here
        }
      }
      return;
    }
    for (int i = 0; i < N_CELLS; i++) {
      if (!(pm & (1u << i))) continue;
      g.mFb = i;
      g.mFbUntil = gt_ + MEM_FEEDBACK_MS;
      if (i != g.seq[g.mIdx]) {
        endGame(g.mLen - 1, 0);
        highScore(1, (uint32_t)(g.mLen - 1), false);
        return;
      }
      beep(memTone(i), 120);
      g.mAt = gt_;
      if (++g.mIdx == g.mLen) {
        if (g.mLen >= MEM_MAX) {
          endGame(MEM_MAX, 0);
          highScore(1, MEM_MAX, false);
          return;
        }
        memAdd();
        return;
      }
    }
    if (reached(gt_, g.mAt + MEM_PRESS_TIMEOUT_MS)) {
      endGame(g.mLen - 1, 0);
      highScore(1, (uint32_t)(g.mLen - 1), false);
    }
  }

  void duelRound() {
    g.dPhase = 0;
    g.dWaitMs = DUEL_WAIT_MIN + rnd(seed_, DUEL_WAIT_MAX - DUEL_WAIT_MIN + 1);
    g.dAt = gt_ + g.dWaitMs;
  }
  void duelPoint(uint8_t who) {
    if (who == 1) g.p1++;
    else g.p2++;
    g.dLast = who;
    g.dPhase = 2;
    g.dAt = gt_ + DUEL_ROUND_END_MS;
  }
  void duelStep(uint16_t pm) {
    if (g.dPhase == 0) {
      bool f1 = pm & HALF_P1, f2 = pm & HALF_P2;
      if (f1 && f2) {
        addEvent("duel: both false start, round replayed");
        beep(250, 200);
        duelRound();
      } else if (f1 || f2) {
        addEvent(f1 ? "duel: player 1 false start, point to player 2" : "duel: player 2 false start, point to player 1");
        beep(250, 300);
        duelPoint(f1 ? 2 : 1);
      } else if (reached(gt_, g.dAt)) {
        g.dPhase = 1;
        g.dCell = (uint8_t)rnd(seed_, 8);
        g.dLitAt = gt_;
        beep(2000, 60);
      }
      return;
    }
    if (g.dPhase == 1) {
      bool a = pm & (1u << g.dCell), b = pm & (1u << (15 - g.dCell));  // player 2's cell = turned 180 degrees
      if (a && b) {
        addEvent("duel: same tick, round replayed");
        duelRound();
      } else if (a || b) {
        uint32_t ms = gt_ - g.dLitAt;
        char e[64];
        snprintf(e, sizeof(e), "duel: player %d %lu ms", a ? 1 : 2, (unsigned long)ms);
        addEvent(e);
        beep(1500, 120);
        highScore(2, ms, true);
        duelPoint(a ? 1 : 2);
      }
      return;
    }
    if (reached(gt_, g.dAt)) {
      if (g.p1 >= DUEL_TARGET || g.p2 >= DUEL_TARGET) endGame(g.p1 * 100 + g.p2, g.p1 > g.p2 ? 1 : 2);
      else duelRound();
    }
  }

  static uint16_t toggleMask(int cell) {
    int r = cell / 4, c = cell % 4;
    uint16_t m = (uint16_t)(1u << cell);
    if (r > 0) m |= (uint16_t)(1u << (cell - 4));
    if (r < 3) m |= (uint16_t)(1u << (cell + 4));
    if (c > 0) m |= (uint16_t)(1u << (cell - 1));
    if (c < 3) m |= (uint16_t)(1u << (cell + 1));
    return m;
  }
  void lightsLevel() {
    int k = g.lLevel + 3;
    if (k > N_CELLS) k = N_CELLS;
    do {
      uint16_t chosen = 0;
      g.lBits = 0;
      for (int i = 0; i < k; i++) {
        int c;
        do c = (int)rnd(seed_, N_CELLS);
        while (chosen & (1u << c));
        chosen |= (uint16_t)(1u << c);
        g.lBits ^= toggleMask(c);
      }
      g.lPressed = chosen;
      if (!g.lBits) g.lRetries++;
    } while (g.lBits == 0);  // never already solved
    g.lStart = g.lBits;
    g.lMoves = 0;
    g.lSolved = false;
  }
  void lightsStep(uint16_t pm) {
    if (g.lSolved) {
      if (reached(gt_, g.lAt)) {
        g.lLevel++;
        lightsLevel();
      }
      return;
    }
    for (int i = 0; i < N_CELLS; i++) {
      if (!(pm & (1u << i))) continue;
      g.lBits ^= toggleMask(i);
      g.lMoves++;
      beep(900, 40);
      if (!g.lBits) {
        g.lSolved = true;
        g.lAt = gt_ + LIGHTS_SOLVED_MS;
        Note n[3] = {{1200, 100}, {1600, 100}, {2000, 200}};
        play(n, 3);
        char e[48];
        snprintf(e, sizeof(e), "lights out: level %d solved in %u moves", g.lLevel, (unsigned)g.lMoves);
        addEvent(e);
        highScore(3, (uint32_t)g.lLevel, false);
        return;
      }
    }
  }

  uint8_t tugNew(uint8_t old, uint8_t base) {
    uint8_t c;
    do c = (uint8_t)(base + rnd(seed_, 8));
    while (c == old);
    return c;
  }
  void tugStep(uint16_t pm) {
    if (pm & (1u << g.t1)) {
      g.h1++;
      g.t1 = tugNew(g.t1, 0);
      beep(1400, 40);
    }
    if (pm & (1u << g.t2)) {
      g.h2++;
      g.t2 = tugNew(g.t2, 8);
      beep(1000, 40);
    }
    int32_t lead = g.h1 - g.h2;
    bool done = lead >= TUG_WIN_LEAD || lead <= -TUG_WIN_LEAD || reached(gt_, g.tEnd);
    if (done) {
      endGame(lead, lead > 0 ? 1 : lead < 0 ? 2 : 0);
      highScore(4, (uint32_t)(g.h1 > g.h2 ? g.h1 : g.h2), false);
    }
  }

  void step(uint32_t now, uint16_t pm, uint16_t rm) {
    (void)rm;
    switch (mode_) {
      case M_MENU:
        for (int i = 0; i < 5; i++)
          if (pm & (1u << i)) {
            startGame((Game)(i + 1));
            return;
          }
        if (gt_ - lastAct_ >= SLEEP_MS) setMode(M_SLEEP);
        else if (gt_ - lastAct_ >= ATTRACT_MS) setMode(M_ATTRACT);
        break;
      case M_ATTRACT:
        if (pm) {  // first press only wakes the menu
          toMenu();
          return;
        }
        if (gt_ - lastAct_ >= SLEEP_MS) setMode(M_SLEEP);
        break;
      case M_SLEEP:
        if (pm) toMenu();
        break;
      case M_COUNT: {
        uint32_t t = gt_ - modeAt_;
        if (t >= 3 * COUNT_STEP_MS) {
          beep(1600, 300);
          startPlay(countGame_);
        } else if (t / COUNT_STEP_MS > countBeeps_) {  // 3, 2, 1: one beep per number
          countBeeps_ = t / COUNT_STEP_MS;
          beep(800, 120);
        }
        break;
      }
      case M_GAME:
        switch (game_) {
          case G_WHACK: whackStep(pm); break;
          case G_MEMORY: memStep(pm); break;
          case G_DUEL: duelStep(pm); break;
          case G_LIGHTS: lightsStep(pm); break;
          case G_TUG: tugStep(pm); break;
          default: toMenu();
        }
        break;
      case M_RESULT:
        if ((pm && gt_ - g.rAt >= RESULT_LOCK_MS) || gt_ - g.rAt >= RESULT_MS) toMenu();
        break;
      case M_SETTINGS:
        settingsStep(now, pm);
        break;
      case M_TEST_LEDS:
        if (gt_ - testAt_ >= 300) {
          testAt_ = gt_;
          if (++testStep_ >= N_CELLS * 3) {
            addEvent("test leds done");
            toMenu();
          }
        }
        break;
      case M_TEST_BUTTONS:
        for (int i = 0; i < N_CELLS; i++)
          if (pm & (1u << i)) {
            char e[48];
            snprintf(e, sizeof(e), "button cell %d (row %d, column %d)", i, i / 4, i % 4);
            addEvent(e);
            testAt_ = gt_;
          }
        testLit_ = (uint16_t)((testLit_ | pm) & ~rm);
        if (gt_ - testAt_ >= 30000) {
          addEvent("test buttons ended (30 s idle)");
          toMenu();
        }
        break;
      case M_TEST_DISPLAY:
        if (gt_ - testAt_ >= (testStep_ == 0 ? 1000u : 500u)) {
          testAt_ = gt_;
          if (++testStep_ > 4) {
            addEvent("test display done");
            toMenu();
          }
        }
        break;
      case M_TEST_BUZZER:
        if (qi_ >= qn_) {
          addEvent("test buzzer done");
          toMenu();
        }
        break;
    }
  }

  void settingsStep(uint32_t now, uint16_t pm) {
    for (int i = 0; i < 4; i++)
      if (pm & (1u << i)) {
        bright_ = (uint8_t)(25 * (i + 1));
        beep(1000, 50);
      }
    if (pm & (1u << 4)) sound_ = false;
    if (pm & (1u << 5)) {
      sound_ = true;
      beep(1000, 80);
    }
    if (pm & (1u << 7)) {
      setHold_ = 7;
      setHoldDone_ = false;
    }
    if (setHold_ == 7 && !btn_[7].stable) setHold_ = -1;
    if (setHold_ == 7 && !setHoldDone_ && btn_[7].heldFor(now, MENU_HOLD_MS)) {
      setHoldDone_ = true;
      resetScores();
      beep(400, 500);
    }
  }

  // ---- what the table shows
  static void put(uint8_t c[3], const uint8_t col[3], uint32_t pct) {
    for (int i = 0; i < 3; i++) c[i] = (uint8_t)(col[i] * pct / 100u);
  }
  uint32_t pulse(uint32_t periodMs, uint32_t maxPct) const {  // triangle 0..maxPct
    uint32_t p = gt_ % periodMs, h = periodMs / 2;
    return (p < h ? p : periodMs - p) * maxPct / h;
  }
  static void num(char* t, long v) {  // right-aligned, 4 characters
    char b[8];
    if (v > 9999) v = 9999;
    if (v < -999) v = -999;
    snprintf(b, sizeof(b), "%4ld", v);
    memcpy(t, b, 4);
    t[4] = 0;
  }
  void render(uint8_t (*cells)[3], char* text, bool& colon, bool& dispOn) {
    static const uint8_t WHITE[3] = {255, 255, 255}, RED[3] = {255, 0, 0}, GREEN[3] = {0, 255, 0};
    switch (mode_) {
      case M_MENU:
        for (int i = 0; i < 5; i++) put(cells[i], GAME_COL[i + 1], 100);
        memcpy(text, "GAME", 5);
        break;
      case M_ATTRACT:
        for (int k = 0; k < N_CELLS; k++) {
          uint32_t h = (k * 16 + gt_ / 20) % 256;
          uint8_t* c = cells[CHAIN[k]];
          if (h < 85) { c[0] = (uint8_t)(255 - h * 3); c[1] = (uint8_t)(h * 3); c[2] = 0; }
          else if (h < 170) { h -= 85; c[0] = 0; c[1] = (uint8_t)(255 - h * 3); c[2] = (uint8_t)(h * 3); }
          else { h -= 170; c[0] = (uint8_t)(h * 3); c[1] = 0; c[2] = (uint8_t)(255 - h * 3); }
        }
        memcpy(text, "GAME", 5);
        break;
      case M_SLEEP:
        dispOn = false;
        break;
      case M_COUNT: {
        uint32_t t = gt_ - modeAt_;
        num(text, (long)(3 - t / COUNT_STEP_MS));
        break;
      }
      case M_GAME:
        renderGame(cells, text, colon);
        break;
      case M_RESULT:
        renderResult(cells, text, colon);
        break;
      case M_SETTINGS:
        for (int i = 0; i < 4; i++) put(cells[i], WHITE, bright_ == 25 * (i + 1) ? 100 : 15);
        put(cells[4], RED, sound_ ? 15 : 100);
        put(cells[5], GREEN, sound_ ? 100 : 15);
        put(cells[7], RED, setHold_ == 7 && !setHoldDone_ ? pulse(400, 100) : 15);
        if (bright_ == 100) memcpy(text, "b100", 5);
        else { num(text, bright_); text[0] = 'b'; }
        break;
      case M_TEST_LEDS: {
        int k = testStep_ / 3, col = testStep_ % 3;
        if (k < N_CELLS) cells[CHAIN[k]][col] = 255;
        num(text, k);
        text[0] = 'L';
        break;
      }
      case M_TEST_BUTTONS:
        for (int i = 0; i < N_CELLS; i++)
          if (testLit_ & (1u << i)) put(cells[i], WHITE, 100);
        memcpy(text, "bUtt", 5);
        break;
      case M_TEST_DISPLAY:
        if (testStep_ == 0) {
          memcpy(text, "8888", 5);
          colon = true;
        } else {
          memcpy(text, "    ", 5);
          text[testStep_ - 1] = '8';
        }
        break;
      case M_TEST_BUZZER:
        memcpy(text, "----", 5);
        break;
    }
  }

  void renderGame(uint8_t (*cells)[3], char* text, bool& colon) {
    static const uint8_t GREEN[3] = {0, 255, 0};
    const uint8_t* col = GAME_COL[game_];
    switch (game_) {
      case G_WHACK:
        put(cells[g.wCell], col, 100);
        num(text, (long)((g.wEnd - gt_ + 999) / 1000));
        break;
      case G_MEMORY:
        if (g.mPhase == 1 && g.mLitOn) put(cells[g.seq[g.mShow]], col, 100);
        if (g.mPhase == 2 && g.mFb >= 0 && !reached(gt_, g.mFbUntil)) put(cells[g.mFb], col, 100);
        num(text, g.mLen);
        break;
      case G_DUEL:
        if (g.dPhase == 1) {
          put(cells[g.dCell], col, 100);
          put(cells[15 - g.dCell], col, 100);
        } else if (g.dPhase == 2) {
          uint16_t half = g.dLast == 1 ? HALF_P1 : HALF_P2;
          for (int i = 0; i < N_CELLS; i++)
            if (half & (1u << i)) put(cells[i], col, 40);
        }
        duelText(text);
        colon = true;
        break;
      case G_LIGHTS:
        for (int i = 0; i < N_CELLS; i++) {
          if (g.lSolved) put(cells[i], GREEN, 60);
          else if (g.lBits & (1u << i)) put(cells[i], col, 100);
        }
        num(text, g.lMoves);
        break;
      case G_TUG: {
        int32_t lead = g.h1 - g.h2;
        if (lead >= TUG_PULSE_LEAD || lead <= -TUG_PULSE_LEAD) {
          uint16_t half = lead > 0 ? HALF_P1 : HALF_P2;
          uint32_t p = pulse(800, 25);
          for (int i = 0; i < N_CELLS; i++)
            if (half & (1u << i)) put(cells[i], col, p);
        }
        put(cells[g.t1], col, 100);
        put(cells[g.t2], col, 100);
        tugText(text, lead);
        break;
      }
      default:
        break;
    }
  }
  void duelText(char* text) const {
    snprintf(text, 5, "%02u%02u", (unsigned)(g.p1 % 100), (unsigned)(g.p2 % 100));
  }
  static void tugText(char* text, int32_t lead) {
    if (lead == 0) {
      memcpy(text, "   0", 5);
      return;
    }
    long a = lead > 0 ? lead : -lead;
    num(text, a);
    text[0] = lead > 0 ? '1' : '2';
  }
  void renderResult(uint8_t (*cells)[3], char* text, bool& colon) {
    const uint8_t* col = GAME_COL[game_];
    if (game_ == G_DUEL || game_ == G_TUG) {
      uint16_t half = g.rWinner == 1 ? HALF_P1 : g.rWinner == 2 ? HALF_P2 : 0xFFFF;
      uint32_t p = g.rWinner ? pulse(600, 100) : 20;
      for (int i = 0; i < N_CELLS; i++)
        if (half & (1u << i)) put(cells[i], col, p);
      if (game_ == G_DUEL) {
        duelText(text);
        colon = true;
      } else if (g.rWinner) {
        memcpy(text, "P1  ", 5);
        text[1] = (char)('0' + g.rWinner);
      } else {
        memcpy(text, "----", 5);
      }
    } else {
      for (int i = 0; i < N_CELLS; i++) put(cells[i], col, 20);
      num(text, g.rScore);
    }
  }

  // ---- state for the console and the page
  const char* stateLine() {
    snprintf(reply_, sizeof(reply_),
             "state mode %s game %s score %ld p1 %u p2 %u rail %u mV %s bright %u sound %s wifi %s", MODE_NAMES[mode_],
             GAME_NAMES[game_], (long)score(), (unsigned)p1(), (unsigned)p2(), (unsigned)rail_.mv,
             rail_.ok ? "ok" : "off", (unsigned)bright_, sound_ ? "on" : "off", pw_[0] ? "on" : "off");
    return reply_;
  }
  long score() const {
    if (mode_ == M_RESULT) return g.rScore;
    if (mode_ != M_GAME) return 0;
    switch (game_) {
      case G_WHACK: return g.wScore;
      case G_MEMORY: return g.mLen - 1;
      case G_LIGHTS: return g.lLevel - 1;
      case G_TUG: return g.h1 - g.h2;
      case G_DUEL: return g.p1 * 100 + g.p2;
      default: return 0;
    }
  }
  unsigned p1() const { return game_ == G_DUEL ? g.p1 : game_ == G_TUG ? (unsigned)g.h1 : 0; }
  unsigned p2() const { return game_ == G_DUEL ? g.p2 : game_ == G_TUG ? (unsigned)g.h2 : 0; }
  long leftS() const {
    if (mode_ != M_GAME) return 0;
    if (game_ == G_WHACK) return (long)((g.wEnd - gt_ + 999) / 1000);
    if (game_ == G_TUG) return (long)((g.tEnd - gt_ + 999) / 1000);
    return 0;
  }
  const char* stateJson(const char* r) {
    char rr[200];
    size_t o = 0;
    for (const char* p = r; *p && o + 1 < sizeof(rr); p++)
      if (*p != '"' && *p != '\\' && (unsigned char)*p >= ' ') rr[o++] = *p;
    rr[o] = 0;
    snprintf(json_, sizeof(json_),
             "{\"reply\":\"%s\",\"mode\":\"%s\",\"game\":\"%s\",\"score\":%ld,\"p1\":%u,\"p2\":%u,\"left_s\":%ld,"
             "\"level\":%d,\"rail\":%s,\"rail_mv\":%u,\"bright\":%u,\"sound\":%s,\"wifi\":%s,"
             "\"hs\":[%lu,%lu,%lu,%lu,%lu]}",
             rr, MODE_NAMES[mode_], GAME_NAMES[game_], score(), p1(), p2(), leftS(),
             game_ == G_MEMORY ? g.mLen : game_ == G_LIGHTS ? g.lLevel : 0, rail_.ok ? "true" : "false",
             (unsigned)rail_.mv, (unsigned)bright_, sound_ ? "true" : "false", pw_[0] ? "true" : "false",
             (unsigned long)hs_[0], (unsigned long)hs_[1], (unsigned long)hs_[2], (unsigned long)hs_[3],
             (unsigned long)hs_[4]);
    return json_;
  }
};

}  // namespace lbg
