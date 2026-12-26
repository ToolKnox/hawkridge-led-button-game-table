// Host build of the table's web API for testing the page in a desktop browser (no board).
// Copyright (c) 2026 Hawkridge. MIT licence, see firmware/LICENSE.
//
// Reads requests on stdin, one per line: "<path>\t<query>", and answers each with one JSON line. Between requests
// the 1 ms step runs on the wall clock (times a speed factor), so countdowns, games and timeouts behave as on the
// board. Extra paths for tests: "/host/rail" with "mv=<5 V rail mV>" sets the simulated rail (default 5000);
// "/host/speed" with "x=<1..50>" runs the simulated clock faster; "/host/press" with "cell=<0..15>" taps a button
// (40 ms); "/host/leds" returns the 16 cell colours of the last frame. Started by serve_page.py; see firmware/README.md.
#include <stdio.h>
#include <string.h>
#include <sys/select.h>
#include <time.h>
#include <unistd.h>

#include <string>

#include "game_logic.h"

static uint64_t wallMs() {
  timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
}

int main() {
  lbg::Table table;
  lbg::Inputs in;
  in.vsensePinMv = 2500;
  uint32_t now = 1000, releaseAt = 0;
  int pressed = -1;
  uint8_t leds[lbg::WS_BYTES] = {0};
  uint64_t simMs = 0, wall = wallMs();
  int speed = 1;
  table.begin(now, 0x5eed1234u);
  std::string buf;
  for (;;) {
    uint64_t w = wallMs();
    simMs += (w - wall) * (uint64_t)speed;
    wall = w;
    while (simMs >= lbg::TICK_MS) {
      simMs -= lbg::TICK_MS;
      now += lbg::TICK_MS;
      if (pressed >= 0 && lbg::reached(now, releaseAt)) {
        in.raw = 0;
        pressed = -1;
      }
      const lbg::Outputs& o = table.tick(now, in);
      if (o.sendLeds) memcpy(leds, o.leds, sizeof(leds));
      if (!o.railOk) memset(leds, 0, sizeof(leds));
      if (table.event()) {
        fprintf(stderr, "event %s\n", table.event());
        table.clearEvent();
      }
    }
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(0, &fds);
    timeval tv = {0, 1000};
    if (select(1, &fds, nullptr, nullptr, &tv) <= 0) continue;
    char c[512];
    ssize_t n = read(0, c, sizeof(c));
    if (n <= 0) return 0;
    buf.append(c, (size_t)n);
    size_t nl;
    while ((nl = buf.find('\n')) != std::string::npos) {
      std::string line = buf.substr(0, nl);
      buf.erase(0, nl + 1);
      size_t a = line.find('\t');
      std::string path = line.substr(0, a), query = a == std::string::npos ? "" : line.substr(a + 1);
      char v[12];
      int32_t x;
      if (path == "/host/rail") {
        if (lbg::queryArg(query.c_str(), "mv", v, sizeof(v)) && lbg::parseInt(v, x) && x >= 0 && x <= 6000)
          in.vsensePinMv = (uint16_t)(x / 2);
        printf("{\"reply\":\"OK\"}\n");
      } else if (path == "/host/speed") {
        if (lbg::queryArg(query.c_str(), "x", v, sizeof(v)) && lbg::parseInt(v, x) && x >= 1 && x <= 50) speed = x;
        printf("{\"reply\":\"OK\"}\n");
      } else if (path == "/host/press") {
        if (lbg::queryArg(query.c_str(), "cell", v, sizeof(v)) && lbg::parseInt(v, x) && x >= 0 && x < 16) {
          in.raw = (uint16_t)(1u << x);
          pressed = x;
          releaseAt = now + 40;
        }
        printf("{\"reply\":\"OK\"}\n");
      } else if (path == "/host/leds") {
        printf("{\"cells\":[");
        for (int cell = 0; cell < lbg::N_CELLS; cell++) {
          int k = 0;
          while (lbg::CHAIN[k] != cell) k++;
          printf("%s[%d,%d,%d]", cell ? "," : "", leds[3 * k + 1], leds[3 * k], leds[3 * k + 2]);
        }
        printf("]}\n");
      } else {
        printf("%s\n", table.api(now, path.c_str(), query.c_str()));
      }
      fflush(stdout);
    }
  }
}
