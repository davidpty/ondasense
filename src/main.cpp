#include <Arduino.h>
#include <WiFi.h>
#ifdef CYD
#include <ESPmDNS.h>
#endif
#include <time.h>
#if __has_include("../config.h")
#include "../config.h"
#endif
#ifndef CSI_HIGH_ACCURACY_MODE
#define CSI_HIGH_ACCURACY_MODE 1
#endif
#ifndef CSI_DISPLAY_ENABLED
#ifdef CYD
#define CSI_DISPLAY_ENABLED 1
#else
#define CSI_DISPLAY_ENABLED 0
#endif
#endif
#ifndef CSI_UTC_OFFSET_SECONDS
#define CSI_UTC_OFFSET_SECONDS (-5 * 60 * 60)
#endif
#ifndef CSI_HOSTNAME
#define CSI_HOSTNAME "motion"
#endif
#ifndef CSI_SCREEN_SAVER_SECONDS
#define CSI_SCREEN_SAVER_SECONDS 60
#endif
#ifndef CSI_WEB_TELEMETRY
#define CSI_WEB_TELEMETRY 1
#endif

#include "Recorder.h"
#include "Sensing.h"
#ifndef BASELINE
#include "HistoryStore.h"
#endif
#ifdef CYD
#include "LiveTrace.h"
#include "Notifications.h"
#endif

Sensing engine;
Recorder logbook;
Reading reading;
const char *labels[] = {"unmarked", "empty",  "walk", "seated",
                        "approach", "depart", "near", "far",
                        "hand",     "fan",    "door"};
unsigned label = 0;
uint32_t cpu = 0, seq = 0;
#if CSI_WEB_TELEMETRY
uint32_t loopGapMaxMs = 0;
#endif
bool started = false;
volatile uint32_t wifiDisconnectCount = 0;
volatile uint8_t wifiDisconnectReason = 0;
char message[32] = "";

void onWiFiEvent(WiFiEvent_t event, WiFiEventInfo_t info) {
  if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
    wifiDisconnectReason = info.wifi_sta_disconnected.reason;
    wifiDisconnectCount = wifiDisconnectCount + 1;
  }
}

const char *state() {
  if (!WiFi.isConnected())
    return "OFFLINE";
#ifdef BASELINE
  return "BASELINE";
#endif
  if (!started)
    return "ERROR";
  if (reading.calibrating)
    return "CALIBRATING";
  if (!reading.ready)
    return "WAIT CSI";
  return reading.motion ? "MOTION" : "IDLE";
}

void command(char c) {
  bool ok = true;
  if (c >= '0' && c <= '9')
    label = c - '0';
  else if (c == 'm')
    label = (label + 1) % (sizeof(labels) / sizeof(labels[0]));
  else if (c == 's')
    ok = logbook.toggle();
#ifndef BASELINE
  else if (c == 'V')
    history::enableEvaluationCapture(true);
  else if (c == 'v')
    history::enableEvaluationCapture(false);
#endif
  else
    ok = engine.control(c);
#ifndef BASELINE
  if (ok && strchr("ac+-<>", c)) history::recorder.mark(history::Configuration);
#endif
  reading = engine.read();
  snprintf(message, sizeof message, "%c  %s", c,
           ok ? "Applied" : "Unavailable");
  char event[96];
  snprintf(event, sizeof event, "E,%lu,%c,%s,%s\n", (unsigned long)millis(), c,
           ok ? "ok" : "rejected", labels[label]);
  logbook.line(event);
}

#if defined(CYD) && CSI_DISPLAY_ENABLED
#include "Display.h"
#endif

#ifdef CYD
#include "WebDashboard.h"
#endif

void connectStation(const char *ssid, const char *pass) {
  if (started)
    engine.end();
  started = false;
  WiFi.setHostname(CSI_HOSTNAME);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  if (ssid && *ssid)
    WiFi.begin(ssid, pass);
  else
    WiFi.begin();
  started = engine.begin();
  configTime(0, 0, "pool.ntp.org", "time.google.com");
  Serial.printf("# started=%d heap=%lu\n", started, ESP.getFreeHeap());
}

void setup() {
  Serial.begin(921600);
  WiFi.onEvent(onWiFiEvent, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  Serial.printf("# CSI Lab v1 ESPectre 3.2.3 sdk=%s flash=%lu heap=%lu\n",
                ESP.getSdkVersion(), ESP.getSketchSize(), ESP.getFreeHeap());
#ifndef BASELINE
  history::begin();
#endif
#ifdef CYD
  liveTraceBegin();
  setupMotionWeb();
#if CSI_DISPLAY_ENABLED
  screenBegin();
#endif
#endif
#ifdef CSI_SSID
  connectStation(CSI_SSID, CSI_PASSWORD);
#else
  connectStation(nullptr, nullptr);
#endif
#ifdef CYD
  ntfyBegin();
#endif
}

void report() {
  char line[400];
  int rssi = WiFi.isConnected() ? WiFi.RSSI() : -128;
  snprintf(line, sizeof line,
           "S,%lu,%lu,%s,%s,%s,%d,%.6f,%.6f,%.1f,%.1f,%.1f,%.1f,%.3f,%lu,%lu,%"
           "lu,%lu,"
           "%lu,%lu,%lu,%u,%d,%lu,%lu\n",
           millis(), seq++, labels[label], state(), reading.high ? "HA" : "LW",
           rssi, reading.score, reading.threshold, reading.generated,
           reading.received, reading.accepted, reading.admitted, reading.fill,
           reading.drops, uint32_t(0), logbook.lost, ESP.getFreeHeap(),
           ESP.getMinFreeHeap(), ESP.getMaxAllocHeap(), cpu,
           uxTaskGetStackHighWaterMark(nullptr), reading.hits,
           reading.packets, reading.target);
  logbook.line(line);
}

void loop() {
  static uint32_t sample = 0, profile = 0, work = 0;
#if CSI_WEB_TELEMETRY
  static uint32_t previousLoopAt = 0, maxLoopGapWindowMs = 0;
#endif
  static bool wifiStateKnown = false, wifiWasConnected = false;
  static uint32_t wifiRetryAt = 0, seenWifiDisconnects = 0;
  static uint8_t wifiRetryStep = 0;
  static const uint32_t wifiRetryDelays[] = {5000, 10000, 20000, 40000, 60000};
  uint32_t now = millis();
#if CSI_WEB_TELEMETRY
  if (previousLoopAt) maxLoopGapWindowMs = max(maxLoopGapWindowMs, now - previousLoopAt);
  previousLoopAt = now;
#endif
#if defined(CYD) && CSI_DISPLAY_ENABLED
  screenTouchLoop(now);
#endif
  uint32_t t = micros();
  engine.poll();
#ifndef BASELINE
  history::drainEvaluationCapture();
#endif
  work += micros() - t;
  now = millis();
  if (wifiDisconnectCount != seenWifiDisconnects) {
    seenWifiDisconnects = wifiDisconnectCount;
#ifndef BASELINE
    history::recorder.mark(history::Offline);
    history::recorder.invalidate();
#endif
    Serial.printf("# wifi disconnected reason=%u\n", wifiDisconnectReason);
  }
  bool wifiConnected = WiFi.isConnected();
#ifndef BASELINE
  history::service(engine.ready(), engine.calibrating(), wifiConnected, engine.intervalMs());
#endif
  if (!wifiStateKnown || wifiConnected != wifiWasConnected) {
    wifiStateKnown = true;
    wifiWasConnected = wifiConnected;
    if (wifiConnected) {
      wifiRetryStep = 0;
      Serial.println("# wifi connected; retry schedule reset");
    } else {
      wifiRetryStep = 0;
      wifiRetryAt = now + wifiRetryDelays[0];
      Serial.println("# wifi offline; retry in 5 seconds");
    }
  } else if (!wifiConnected && int32_t(now - wifiRetryAt) >= 0) {
    bool requested = WiFi.reconnect();
    if (wifiRetryStep + 1 < sizeof(wifiRetryDelays) / sizeof(wifiRetryDelays[0]))
      ++wifiRetryStep;
    wifiRetryAt = now + wifiRetryDelays[wifiRetryStep];
    Serial.printf("# wifi retry requested=%d next=%lu seconds\n", requested,
                  (unsigned long)(wifiRetryDelays[wifiRetryStep] / 1000));
  }
  if (now - profile >= 1000) {
    cpu = work / (now - profile); // thousandths of one core in sensor.loop()
#if CSI_WEB_TELEMETRY
    loopGapMaxMs = maxLoopGapWindowMs;
    maxLoopGapWindowMs = 0;
#endif
    work = 0;
    profile = now;
  }
  if (Serial.available()) {
    char key = Serial.read();
#if defined(CYD) && CSI_DISPLAY_ENABLED
    if (key && strchr("XYxyZ", key))
      adjustOrientation(key);
#endif
    if (strchr("ac+-<>smVv0123456789", key) && key)
      command(key);
  }
  if (now - sample >= 100) {
    sample = now;
    reading = engine.read();
#ifdef CYD
    ntfySample(reading.ready, reading.calibrating, reading.motion, now);
#endif
    static bool wasCalibrating = false;
    if (wasCalibrating && !reading.calibrating)
      engine.startupCalibrationFinished();
    wasCalibrating = reading.calibrating;
    report();
#ifdef CYD
    liveTraceSample(now, reading);
#if CSI_DISPLAY_ENABLED
    if (displayView == 0) graphDrawPending = true;
#endif
#endif
  }
#ifdef CYD
#if CSI_DISPLAY_ENABLED
  screenLoop(now);
#endif
  serviceMotionWeb(now);
#endif
  delay(1);
}
