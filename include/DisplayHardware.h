#pragma once
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <Preferences.h>
#include <time.h>

Preferences orientation;
uint8_t axes = 0;

class Panel : public lgfx::LGFX_Device {
  lgfx::Bus_SPI bus;
  lgfx::Panel_ILI9341_2 lcd;

public:
  Panel() {
    auto b = bus.config();
    b.spi_host = SPI2_HOST;
    b.pin_mosi = 13;
    b.pin_miso = 12;
    b.pin_sclk = 14;
    b.pin_dc = 2;
    b.freq_write = 40000000;
    bus.config(b);
    lcd.setBus(&bus);
    auto p = lcd.config();
    p.pin_cs = 15;
    p.pin_rst = -1;
    p.invert = true;
    lcd.config(p);
    setPanel(&lcd);
  }
} display;

// Software SPI leaves the other hardware peripheral free for microSD.
int readXptAxis(uint8_t cmd) {
  digitalWrite(33, LOW);
  for (int i = 7; i >= 0; --i) {
    digitalWrite(32, (cmd >> i) & 1);
    digitalWrite(25, HIGH);
    delayMicroseconds(1);
    digitalWrite(25, LOW);
  }
  int v = 0;
  for (int i = 0; i < 16; ++i) {
    digitalWrite(25, HIGH);
    delayMicroseconds(1);
    v = v * 2 + digitalRead(39);
    digitalWrite(25, LOW);
  }
  digitalWrite(33, HIGH);
  return (v >> 3) & 4095;
}
enum class TouchGestureEvent : uint8_t { NONE, SHORT_RELEASE, LONG_PRESS, LONG_RELEASE };
TouchGestureEvent touchGesture(int &x, int &y, uint32_t &heldMs) {
  static bool tracking = false;
  static bool longPressFired = false;
  static uint32_t pressedAt = 0, lastGestureAt = 0;
  static int pressedX = 0, pressedY = 0;
  const uint32_t now = millis();
  if (!digitalRead(36)) {
    if (tracking) {
      heldMs = now - pressedAt;
      if (!longPressFired && heldMs >= 800) {
        longPressFired = true;
        x = pressedX;
        y = pressedY;
        return TouchGestureEvent::LONG_PRESS;
      }
      return TouchGestureEvent::NONE;
    }
    if (now - lastGestureAt < 60) return TouchGestureEvent::NONE;
    int a = 0, b = 0;
    for (int i = 0; i < 4; ++i) {
      a += readXptAxis(0x90);
      b += readXptAxis(0xd0);
    }
    if (a < 200 || b < 200 || digitalRead(36)) return TouchGestureEvent::NONE;
    pressedX = constrain(map(a / 4, 200, 3700, 0, 319), 0L, 319L);
    pressedY = constrain(map(b / 4, 240, 3800, 0, 239), 0L, 239L);
    if (axes & 4) pressedX = 319 - pressedX;
    if (axes & 8) pressedY = 239 - pressedY;
    pressedAt = now;
    longPressFired = false;
    tracking = true;
    return TouchGestureEvent::NONE;
  }
  if (!tracking) return TouchGestureEvent::NONE;
  tracking = false;
  lastGestureAt = now;
  x = pressedX;
  y = pressedY;
  heldMs = now - pressedAt;
  const bool wasLongPress = longPressFired;
  longPressFired = false;
  return wasLongPress ? TouchGestureEvent::LONG_RELEASE :
                        TouchGestureEvent::SHORT_RELEASE;
}
