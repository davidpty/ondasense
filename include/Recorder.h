#pragma once
#include <Arduino.h>
#ifdef CYD
#include <SD.h>
#include <SPI.h>
#include <atomic>
#endif

// USB is always available. SD is optional and drained by a lower priority task.
class Recorder {
#ifdef CYD
  struct Row {
    char text[400];
  };
  QueueHandle_t rows = nullptr;
  File file;
  std::atomic<bool> writing{false}, closing{false}, error{false};
  static void writer(void *context) {
    auto &r = *static_cast<Recorder *>(context);
    Row row;
    uint32_t last = 0;
    while (true) {
      if (xQueueReceive(r.rows, &row, pdMS_TO_TICKS(100))) {
        if (r.writing && !r.error) {
          size_t n = strlen(row.text);
          if (r.file.write((const uint8_t *)row.text, n) != n) {
            r.error = true;
            r.closing = true;
          }
        }
      } else if (r.closing) {
        r.file.close();
        r.writing = false;
        r.closing = false;
      }
      if (r.writing && millis() - last > 2000) {
        r.file.flush();
        last = millis();
      }
    }
  }
#endif
public:
  uint32_t lost = 0;
  const char *status() {
#ifdef CYD
    if (closing)
      return "Closing";
    if (error)
      return "SD error";
    if (writing)
      return "Stop SD";
#endif
    return "Start SD";
  }
  bool toggle() {
#ifdef CYD
    if (closing)
      return false;
    if (writing) {
      closing = true;
      return true;
    }
    error = true;
    if (!rows) {
      rows = xQueueCreate(16, sizeof(Row));
      if (!rows)
        return false;
      if (xTaskCreate(writer, "sd", 4096, this, 1, nullptr) != pdPASS) {
        vQueueDelete(rows);
        rows = nullptr;
        return false;
      }
    }
    if (!SD.begin(5))
      return false;
    char path[24];
    snprintf(path, sizeof path, "/CSI%08lX.csv", (unsigned long)esp_random());
    if (SD.exists(path))
      return false;
    file = SD.open(path, FILE_WRITE);
    if (!file)
      return false;
    Serial.printf("# file %s\n", path);
    error = false;
    writing = true;
    return true;
#else
    return false;
#endif
  }
  void line(const char *text) {
    Serial.print(text);
#ifdef CYD
    if (writing && !closing) {
      Row row{};
      strlcpy(row.text, text, sizeof row.text);
      if (xQueueSend(rows, &row, 0) != pdTRUE)
        ++lost;
    }
#endif
  }
};
