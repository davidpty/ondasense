#pragma once
#include "DisplayHardware.h"
constexpr uint16_t bg = 0x0000, tile = 0x2104, ink = 0xffff, mint = 0x07e0,
                   dim = 0x8cf4, accent = 0xfe26;
unsigned tab = 0;
bool dirty = true;
bool screenAwake = true;
bool screenManualOff = false;
bool screenPowerPressConsumed = false;
uint32_t screenLastActivity = 0;
#include "HistoryStore.h"
#include "DisplayGraph.h"
#include "DisplayControls.h"
void drawStatus() {
  constexpr uint16_t bannerBg = bg;
  constexpr uint16_t screenInk = ink;
  display.fillRect(0, 0, 320, 36, bannerBg);
  if (reading.calibrating) {
    unsigned pct = reading.target ? (unsigned)fminf(100.f, reading.packets * 100.f / reading.target) : 0;
    char progress[24];
    snprintf(progress, sizeof progress, "CALIBRATING %u%%", pct);
    display.setTextSize(2);
    display.setTextColor(screenInk, bannerBg);
    display.setCursor((320 - strlen(progress) * 12) / 2, 9);
    display.print(progress);
  } else {
    const char *status = state();
    display.setTextSize(3);
    display.setTextColor(reading.motion ? 0xf800 : mint, bannerBg);
    int statusWidth = strlen(status) * 18;
    display.setCursor((320 - statusWidth) / 2, 2);
    display.print(status);
  }
}
void drawTotals() {
  constexpr uint16_t screenBg = bg;
  constexpr uint16_t screenInk = ink;
  display.fillRect(0, 36, 320, 26, screenBg);
  char last[6];
  uint8_t peakHour = 0;
  time_t current = time(nullptr);
  const time_t lastMotion = lastMotionEpoch();
  if (!lastMotion || current < 1700000000 || lastMotion > current)
    strlcpy(last, "--:--", sizeof(last));
  else {
    int64_t localSeconds = int64_t(lastMotion) + CSI_UTC_OFFSET_SECONDS;
    localSeconds %= 86400;
    if (localSeconds < 0) localSeconds += 86400;
    snprintf(last, sizeof last, "%02lu:%02lu",
             (unsigned long)(localSeconds / 3600),
             (unsigned long)(localSeconds / 60 % 60));
  }
  uint32_t peak = busiestHourWeek(current, peakHour);

  // Center the complete row while keeping each label beside its value. Draw
  // the peak separator directly because the built-in font lacks an en dash.
  display.setTextSize(1);
  const int labelWidth = max(display.textWidth("LAST"), display.textWidth("PEAK"));
  display.setTextSize(2);
  const int valueWidth = display.textWidth("00:00");
  constexpr int labelValueGap = 5;
  constexpr int groupGap = 12;
  constexpr int separatorWidth = 12;
  const int lineWidth = labelWidth + labelValueGap + valueWidth + groupGap +
                        labelWidth + labelValueGap + valueWidth * 2 +
                        separatorWidth;
  const int left = (320 - lineWidth) / 2;
  const int textY = 40;
  const int labelY = 44;
  display.setTextColor(screenInk, screenBg);
  display.setTextSize(1);
  display.setCursor(left, labelY);
  display.print("LAST");
  display.setTextSize(2);
  display.setCursor(left + labelWidth + labelValueGap, textY);
  display.print(last);

  const int peakX = left + labelWidth + labelValueGap + valueWidth + groupGap;
  display.setTextSize(1);
  display.setCursor(peakX, labelY);
  display.print("PEAK");
  display.setTextSize(2);
  const int peakStartX = peakX + labelWidth + labelValueGap;
  if (peak) {
    char hour[8];
    snprintf(hour, sizeof(hour), "%02u:00", peakHour);
    display.setCursor(peakStartX, textY);
    display.print(hour);
    display.drawFastHLine(peakStartX + valueWidth + 2, textY + 8,
                          separatorWidth - 4,
                          screenInk);
    snprintf(hour, sizeof(hour), "%02u:00", (peakHour + 1) % 24);
    display.setCursor(peakStartX + valueWidth + separatorWidth, textY);
    display.print(hour);
  } else {
    display.drawFastHLine(peakStartX + 2, textY + 8, 8, screenInk);
  }
}
void render() {
  constexpr uint16_t screenBg = bg;
  if (dirty) {
    graphFrameValid = false;
    graphFullRedrawRow = 0;
    display.fillScreen(0x0000);
    display.fillRect(0, 0, 320, 62, screenBg);
    display.fillRect(0, graphTop, 30, graphHeight + 22, screenBg);
    display.fillRect(310, graphTop, 10, graphHeight + 22, screenBg);
    display.fillRect(0, graphTop + graphHeight + 10, 320,
                     240 - graphTop - graphHeight - 10, screenBg);
  }
  drawStatus();
  drawTotals();
  drawAxes();
  graphDrawPending = true;
  dirty = false;
  historyChanged = false;
}
void screenTouchLoop(uint32_t now) {
  int x, y;
  uint32_t heldMs;
  const TouchGestureEvent gesture = touchGesture(x, y, heldMs);
  if (gesture == TouchGestureEvent::NONE) return;
  if (gesture == TouchGestureEvent::LONG_RELEASE && screenPowerPressConsumed) {
    screenPowerPressConsumed = false;
    return;
  }
  if (!screenAwake) {
    if (gesture == TouchGestureEvent::LONG_PRESS) return;
    screenLastActivity = now;
    screenAwake = true;
    screenManualOff = false;
    digitalWrite(21, HIGH);
    dirty = true;
    return;
  }
  if (x >= 30 && x < 310 && y >= graphTop && y < graphTop + graphHeight + 20) {
    screenLastActivity = now;
    if (gesture == TouchGestureEvent::LONG_PRESS) {
      screenAwake = false;
      screenManualOff = true;
      screenPowerPressConsumed = true;
      digitalWrite(21, LOW);
    } else if (gesture == TouchGestureEvent::SHORT_RELEASE) {
      const int direction = x < 170 ? -1 : 1;
      displayView = (displayView + direction + 7) % 7;
      history::requestedView = displayView;
      dirty = true;
    }
    return;
  }
}
void screenLoop(uint32_t now) {
  static bool saverTimerStarted = false;
  static bool wasMotion = false;
  if (!reading.ready) {
    saverTimerStarted = false;
    wasMotion = false;
  } else {
    if (!saverTimerStarted || reading.motion || wasMotion != reading.motion)
      screenLastActivity = now;
    saverTimerStarted = true;
    wasMotion = reading.motion;
  }
  if (CSI_SCREEN_SAVER_SECONDS > 0 && reading.ready) {
    if (reading.motion && !screenAwake && !screenManualOff) {
      screenAwake = true;
      screenLastActivity = now;
      digitalWrite(21, HIGH);
      dirty = true;
    } else if (!reading.motion && screenAwake &&
               now - screenLastActivity >= uint32_t(CSI_SCREEN_SAVER_SECONDS) * 1000UL) {
      screenAwake = false;
      screenManualOff = false;
      digitalWrite(21, LOW);
    }
  }
  static uint32_t lastPlotRevision = 0;
  if (displayView) {
    const uint32_t end = history::plotVersion();
    if (end != lastPlotRevision) {
      lastPlotRevision = end;
      historyChanged = true;
    }
  }
  time_t clockNow = time(nullptr);
  bool timeValid = clockNow >= 1700000000;
  static bool lastTimeValid = false;
  if (timeValid != lastTimeValid) historyChanged = true;
  lastTimeValid = timeValid;
  static uint32_t axisMinute = 0;
  if (displayView && timeValid && axisMinute != uint32_t(clockNow/60)) {
    axisMinute = clockNow/60;
    historyChanged = true;
  }
  if (displayView && historyChanged) graphDrawPending = true;
  static uint32_t lastStatsRefresh = 0;
  bool statsChanged = historyChanged || now - lastStatsRefresh >= 1000;
  if (statsChanged) lastStatsRefresh = now;
  static bool lastReady = false;
  static bool lastMotion = false;
  static unsigned lastCalibrationPct = 101;
  static bool wasCalibrating = false;
  bool statusChanged = false;
  unsigned calibrationPct = reading.calibrating && reading.target
      ? (unsigned)fminf(100.f, reading.packets * 100.f / reading.target) : 101;
  if (reading.calibrating && (!wasCalibrating || calibrationPct != lastCalibrationPct)) {
    lastCalibrationPct = calibrationPct;
    statusChanged = true;
  }
  if (reading.calibrating != wasCalibrating) statusChanged = true;
  wasCalibrating = reading.calibrating;
  if (reading.ready != lastReady) statusChanged = true;
  lastReady = reading.ready;
  if (reading.motion != lastMotion) { lastMotion = reading.motion; statusChanged = true; }
  if (dirty) render();
  else {
    if (statusChanged) drawStatus();
    if (statsChanged) {
      drawTotals();
      historyChanged = false;
    }
    if (displayView && statsChanged && graphDrawPending && screenAwake && digitalRead(36))
      drawAxes();
    if (graphDrawPending && screenAwake && digitalRead(36)) {
      graphDrawPending = !chart();
    }
  }
}
