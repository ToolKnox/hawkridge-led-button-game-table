// LED button game table firmware - ESP32-S3-DevKitC-1 (FQBN esp32:esp32:esp32s3:CDCOnBoot=cdc),
// docs/firmware-spec.md. Copyright (c) 2026 Hawkridge. MIT licence, see firmware/LICENSE.
//
// This file only maps pins, the ADC, the RMT (WS2812B), the TM1637 bit-bang, LEDC (buzzer), Wi-Fi, the web server
// and NVS. Every decision is made in game_logic.h (host-tested). Core 1 (loop): 1 ms step + USB console.
// Core 0 (web task): access point + page.
#include <Arduino.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_random.h>
#include <esp_task_wdt.h>

#include "config.h"
#include "game_logic.h"
#include "pins.h"
#include "web_page.h"

static lbg::Table table;
static SemaphoreHandle_t tableLock;
static Preferences prefs;
static WebServer server(80);
static volatile bool apRestart = true;
static uint32_t nextUs;

static bool rmtOn = false;
static uint16_t toneNow = 0;
static bool toneAttached = false;
static rmt_data_t rmtBuf[lbg::WS_SYMS];
static lbg::Sym syms[lbg::WS_SYMS];
static lbg::TmStep tmSteps[lbg::TM_MAX_STEPS];

static const char* NVS_NS = "ledgame";

struct Hal {
  void outLow(int p) {
    pinMode(p, OUTPUT);
    digitalWrite(p, LOW);
  }
  void inPullup(int p) { pinMode(p, INPUT_PULLUP); }
};

// ---- outputs
static void holdLow() {  // rail lost: the unpowered 74AHCT125 must see no input
  if (rmtOn) {
    rmtDeinit(PIN_LED_DATA);
    rmtOn = false;
  }
  pinMode(PIN_LED_DATA, OUTPUT);
  digitalWrite(PIN_LED_DATA, LOW);
  digitalWrite(PIN_TM_CLK, LOW);
  digitalWrite(PIN_TM_DIO, LOW);
}

static void railUp() {
  if (!rmtOn) rmtOn = rmtInit(PIN_LED_DATA, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_2, lbg::WS_RMT_HZ);
  rmtSetEOT(PIN_LED_DATA, 0);
  digitalWrite(PIN_TM_CLK, HIGH);  // TM1637 lines idle high
  digitalWrite(PIN_TM_DIO, HIGH);
  delayMicroseconds(lbg::TM_HALF_US);
}

static void sendLeds(const uint8_t* bytes) {
  if (!rmtOn) return;
  int n = lbg::wsSymbols(bytes, lbg::WS_BYTES, syms);
  for (int i = 0; i < n; i++) {
    rmtBuf[i].duration0 = syms[i].d0;
    rmtBuf[i].level0 = syms[i].l0;
    rmtBuf[i].duration1 = syms[i].d1;
    rmtBuf[i].level1 = syms[i].l1;
  }
  rmtWrite(PIN_LED_DATA, rmtBuf, n, 5);  // 16 pixels: 0.48 ms + 80 us reset
}

static void sendDisplay(const lbg::Outputs& o) {
  int n = lbg::tmFrame(o.seg, o.tmBright, o.tmOn, tmSteps);
  for (int i = 0; i < n; i++) {  // one line changes per step; about 4 ms per frame, at most 20 Hz
    digitalWrite(PIN_TM_CLK, tmSteps[i].clk ? HIGH : LOW);
    digitalWrite(PIN_TM_DIO, tmSteps[i].dio ? HIGH : LOW);
    delayMicroseconds(lbg::TM_HALF_US);
  }
}

static void setTone(uint16_t hz) {
  if (hz == toneNow) return;
  toneNow = hz;
  if (hz) {
    if (!toneAttached) toneAttached = ledcAttach(PIN_BUZZER, hz, 8);
    if (toneAttached) ledcWriteTone(PIN_BUZZER, hz);  // 50 % square wave
  } else if (toneAttached) {
    ledcWriteTone(PIN_BUZZER, 0);  // duty 0: pin LOW
  }
}

// ---- NVS
static void loadStored() {
  prefs.begin(NVS_NS, true);
  table.loadSettings(prefs.getUChar("bright", lbg::BRIGHT_DEF), prefs.getUChar("sound", 1));
  uint32_t hs[5];
  char key[4] = "hs1";
  for (int i = 0; i < 5; i++) {
    key[2] = (char)('1' + i);
    hs[i] = prefs.getULong(key, 0);
  }
  table.loadScores(hs);
  table.loadWifi(prefs.getString("wifipw", "").c_str());
  prefs.end();
}

// Runs only after a settings change, a new high score or `wifi` (never inside a frame).
static void saveStored(uint8_t bits, uint8_t bright, bool sound, const uint32_t* hs, const char* pw) {
  prefs.begin(NVS_NS, false);
  if (bits & lbg::SAVE_SETTINGS) {
    prefs.putUChar("bright", bright);
    prefs.putUChar("sound", sound ? 1 : 0);
  }
  if (bits & lbg::SAVE_SCORES) {
    char key[4] = "hs1";
    for (int i = 0; i < 5; i++) {
      key[2] = (char)('1' + i);
      prefs.putULong(key, hs[i]);
    }
  }
  if (bits & lbg::SAVE_WIFI) prefs.putString("wifipw", pw);
  prefs.end();
}

// ---- web (core 0)
static void appendEnc(String& q, const String& v) {
  for (size_t i = 0; i < v.length(); i++) {
    char c = v[i];
    if (c == '%' || c == '&' || c == '+' || c == '#' || c == '=' || c == ' ') {
      char b[4];
      snprintf(b, sizeof(b), "%%%02X", (unsigned char)c);
      q += b;
    } else {
      q += c;
    }
  }
}

static void apiRoute() {
  static char reply[760];
  String q;
  for (int i = 0; i < server.args(); i++) {
    if (server.argName(i) == "plain") continue;
    if (q.length()) q += '&';
    q += server.argName(i);
    q += '=';
    appendEnc(q, server.arg(i));
  }
  String path = server.uri();
  xSemaphoreTake(tableLock, portMAX_DELAY);
  const char* j = table.api(millis(), path.c_str(), q.c_str());
  strncpy(reply, j, sizeof(reply) - 1);
  reply[sizeof(reply) - 1] = 0;
  xSemaphoreGive(tableLock);
  server.send(200, "application/json", reply);
}

static void restartAp(bool& apOn) {
  char pass[64];
  xSemaphoreTake(tableLock, portMAX_DELAY);
  strncpy(pass, table.wifiPassword(), sizeof(pass) - 1);
  pass[sizeof(pass) - 1] = 0;
  xSemaphoreGive(tableLock);
  if (apOn) {
    server.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_OFF);
    apOn = false;
  }
  if (pass[0]) {  // no default password: the access point runs only after "wifi <password>" on the console
    uint64_t mac = ESP.getEfuseMac();
    char ssid[20];
    snprintf(ssid, sizeof(ssid), "LED-Game-%02X%02X", (unsigned)((mac >> 32) & 0xff), (unsigned)((mac >> 40) & 0xff));
    WiFi.mode(WIFI_AP);
    if (WiFi.softAP(ssid, pass)) {
      server.begin();
      apOn = true;
      Serial.printf("wifi access point %s, page http://192.168.4.1/\n", ssid);  // never the password
    }
  } else {
    Serial.println("wifi off (set a password with: wifi <password>)");
  }
  memset(pass, 0, sizeof(pass));
}

static void webTask(void*) {
  bool apOn = false;
  server.on("/", HTTP_GET, [] { server.send(200, "text/html", WEB_PAGE); });
  server.on("/api/state", HTTP_GET, apiRoute);
  server.on("/api/start", HTTP_POST, apiRoute);
  server.on("/api/stop", HTTP_POST, apiRoute);
  server.on("/api/set", HTTP_POST, apiRoute);
  server.onNotFound([] { server.send(404, "text/plain", "not found"); });
  for (;;) {
    if (apRestart) {
      apRestart = false;
      restartAp(apOn);
    }
    if (apOn) server.handleClient();
    vTaskDelay(pdMS_TO_TICKS(2));
  }
}

// ---- setup / loop (core 1)
void setup() {
  // Safe state first (spec "Safe defaults" 1): LED data, TM1637 lines and buzzer LOW, then the button pull-ups.
  Hal hal;
  lbg::safeBoot(hal);

  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);  // never wait for a USB host that is not there
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_VSENSE, ADC_11db);

  tableLock = xSemaphoreCreateMutex();
  table.begin(millis(), esp_random());
  loadStored();
  Serial.println("LED button game table " FW_VERSION " ready, type help");

  xTaskCreatePinnedToCore(webTask, "web", 6144, nullptr, 1, nullptr, 0);

  // Task watchdog on the loop task: 2 s, panic = reset (the table then boots dark until the rail is seen).
  esp_task_wdt_config_t wdt = {.timeout_ms = 2000, .idle_core_mask = 0, .trigger_panic = true};
  if (esp_task_wdt_reconfigure(&wdt) != ESP_OK) esp_task_wdt_init(&wdt);
  esp_task_wdt_add(nullptr);
  nextUs = micros();
}

void loop() {
  uint32_t us = micros();
  if ((int32_t)(us - nextUs) < 0) return;
  nextUs += lbg::TICK_MS * 1000u;
  if ((uint32_t)(us - nextUs) > 20000u) nextUs = us + lbg::TICK_MS * 1000u;  // resync after a long stall

  lbg::Inputs in;
  for (int i = 0; i < lbg::N_CELLS; i++)
    if (digitalRead(BTN_PINS[i]) == LOW) in.raw = (uint16_t)(in.raw | (1u << i));
  in.menuRaw = digitalRead(PIN_MENU) == LOW;
  in.vsensePinMv = (uint16_t)analogReadMilliVolts(PIN_VSENSE);

  static char reply[520], event[620], pw[64];
  static lbg::Outputs o;
  static uint32_t hs[5];
  uint8_t bright = 0;
  bool sound = false;
  reply[0] = event[0] = 0;

  xSemaphoreTake(tableLock, portMAX_DELAY);
  uint32_t now = millis();
  o = table.tick(now, in);
  while (Serial.available() > 0) {
    table.feed(now, (char)Serial.read());
    if (table.reply()) {  // one reply per line; print it before the next line is parsed
      strncpy(reply, table.reply(), sizeof(reply) - 1);
      table.clearReply();
      xSemaphoreGive(tableLock);
      Serial.println(reply);
      reply[0] = 0;
      xSemaphoreTake(tableLock, portMAX_DELAY);
    }
  }
  if (table.event()) {
    strncpy(event, table.event(), sizeof(event) - 1);
    table.clearEvent();
  }
  uint8_t bits = table.takeSave();
  if (bits) {
    bright = table.bright();
    sound = table.sound();
    memcpy(hs, table.scores(), sizeof(hs));
    strncpy(pw, table.wifiPassword(), sizeof(pw) - 1);
  }
  xSemaphoreGive(tableLock);

  if (!o.railOk) {
    holdLow();
  } else {
    if (o.railEdge) railUp();
    if (o.sendLeds) sendLeds(o.leds);
    if (o.sendDisplay) sendDisplay(o);
  }
  setTone(o.railOk ? o.toneHz : 0);
  if (event[0]) Serial.println(event);
  if (bits) {
    saveStored(bits, bright, sound, hs, pw);
    memset(pw, 0, sizeof(pw));
    if (bits & lbg::SAVE_WIFI) apRestart = true;
  }
  esp_task_wdt_reset();
}
