#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include <time.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

struct HistoryBucket {
  uint32_t id = 0;
  uint16_t count = 0;
};
constexpr unsigned historyBucketCount = 1152;
constexpr unsigned legacyHistoryBucketCount = 144;
constexpr uint32_t historyPersistIntervalMs = 30000;
constexpr unsigned previousHistoryBucketCount = 1008;

struct CompactHistory {
  uint32_t newestId = 0;
  uint16_t counts[historyBucketCount]{};
};

struct CompactHistoryV4 {
  uint32_t newestId = 0;
  uint16_t counts[previousHistoryBucketCount]{};
};

struct HistoryPersistResult {
  uint32_t revision = 0;
#if defined(CSI_WEB_TELEMETRY) && CSI_WEB_TELEMETRY
  uint32_t durationUs = 0;
  uint32_t bytesWritten = 0;
#endif
  bool success = false;
};

HistoryBucket history[historyBucketCount]{};
Preferences historyStore;
QueueHandle_t historyWriteQueue = nullptr;
QueueHandle_t historyResultQueue = nullptr;
CompactHistory historyPendingSnapshot{};
uint32_t historyPendingRevision = 0;
uint64_t historyPendingLastMotion = 0;
bool historyDirty = false;
bool historyWriteInFlight = false;
bool historyWriterAvailable = false;
time_t lastMotionEpoch = 0;
bool historyChanged = false;
uint32_t historyLastPersist = 0;
uint32_t historyNextAttempt = 0;
uint32_t historyRevision = 0;
#if defined(CSI_WEB_TELEMETRY) && CSI_WEB_TELEMETRY
uint32_t historyPersistLastDurationMs = 0;
uint32_t historyPersistLastBytes = 0;
uint32_t historyPersistFailureCount = 0;
enum class HistoryPersistState : uint8_t { IDLE, PENDING, SAVED, FAILED, UNAVAILABLE };
HistoryPersistState historyPersistState = HistoryPersistState::IDLE;

const char *historyPersistStateName() {
  switch (historyPersistState) {
    case HistoryPersistState::IDLE: return historyDirty ? "DIRTY" : "IDLE";
    case HistoryPersistState::PENDING: return "SAVING";
    case HistoryPersistState::SAVED: return "SAVED";
    case HistoryPersistState::FAILED: return "FAILED";
    case HistoryPersistState::UNAVAILABLE: return "NO WRITER";
  }
  return "UNKNOWN";
}
#endif

void makeCompactHistory(CompactHistory &compact) {
  uint32_t newest = lastMotionEpoch >= 1700000000
      ? uint32_t(lastMotionEpoch / 600) : 0U;
  if (!newest) {
    for (const auto &bucket : history) {
      if (bucket.count && bucket.id > newest) newest = bucket.id;
    }
  }
  compact.newestId = newest;
  for (unsigned age = 0; age < historyBucketCount; ++age) {
    const uint32_t id = newest - age;
    const HistoryBucket &bucket = history[id % historyBucketCount];
    compact.counts[age] = bucket.id == id ? bucket.count : 0U;
  }
}

void restoreCompactHistory(const CompactHistory &compact) {
  memset(history, 0, sizeof history);
  for (unsigned age = 0; age < historyBucketCount; ++age) {
    const uint32_t id = compact.newestId - age;
    history[id % historyBucketCount] = {id, compact.counts[age]};
  }
}

void historyWriterTask(void *) {
  Preferences writer;
  const bool opened = writer.begin("motion", false);
  uint8_t request = 0;
  for (;;) {
    if (xQueueReceive(historyWriteQueue, &request, portMAX_DELAY) != pdTRUE) continue;
#if defined(CSI_WEB_TELEMETRY) && CSI_WEB_TELEMETRY
    const uint32_t started = micros();
#endif
    size_t bytes = 0;
    bool success = opened;
    if (success) {
      bytes = writer.putBytes("histv5", &historyPendingSnapshot,
                              sizeof(historyPendingSnapshot));
      success = bytes == sizeof(historyPendingSnapshot);
    }
    if (success) {
      success = writer.putULong64("lastMotion", historyPendingLastMotion) == sizeof(uint64_t);
    }
    if (success) {
      success = writer.putUChar("histVer", 5U) == 1U;
    }
    if (success && writer.isKey("histv4")) writer.remove("histv4");
    if (success && writer.isKey("histv3")) writer.remove("histv3");
    if (success && writer.isKey("histv2")) writer.remove("histv2");

    HistoryPersistResult result;
    result.revision = historyPendingRevision;
#if defined(CSI_WEB_TELEMETRY) && CSI_WEB_TELEMETRY
    result.durationUs = micros() - started;
    result.bytesWritten = static_cast<uint32_t>(bytes);
#endif
    result.success = success;
    xQueueSend(historyResultQueue, &result, portMAX_DELAY);
  }
}

bool historyStartWriter() {
  historyWriteQueue = xQueueCreate(1, sizeof(uint8_t));
  historyResultQueue = xQueueCreate(1, sizeof(HistoryPersistResult));
  if (!historyWriteQueue || !historyResultQueue) {
    if (historyWriteQueue) vQueueDelete(historyWriteQueue);
    if (historyResultQueue) vQueueDelete(historyResultQueue);
    historyWriteQueue = nullptr;
    historyResultQueue = nullptr;
    return false;
  }
  if (xTaskCreate(historyWriterTask, "history-nvs", 6144, nullptr,
                  tskIDLE_PRIORITY + 1, nullptr) != pdPASS) {
    vQueueDelete(historyWriteQueue);
    vQueueDelete(historyResultQueue);
    historyWriteQueue = nullptr;
    historyResultQueue = nullptr;
    return false;
  }
  return true;
}

void historyBegin() {
  historyStore.begin("motion", false);
  lastMotionEpoch = time_t(historyStore.getULong64("lastMotion", 0));
  const size_t compactSize = historyStore.getBytesLength("histv5");
  bool compactLoaded = false;
  if (historyStore.getUChar("histVer", 0) == 5 &&
      compactSize == sizeof(CompactHistory)) {
    static CompactHistory compact;
    if (historyStore.getBytes("histv5", &compact, sizeof compact) == sizeof compact) {
      restoreCompactHistory(compact);
      compactLoaded = true;
    }
  }
  if (!compactLoaded && historyStore.getUChar("histVer", 0) == 4 &&
      historyStore.getBytesLength("histv4") == sizeof(CompactHistoryV4)) {
    CompactHistoryV4 compact;
    if (historyStore.getBytes("histv4", &compact, sizeof compact) == sizeof compact) {
      memset(history, 0, sizeof history);
      for (unsigned age = 0; age < previousHistoryBucketCount; ++age) {
        const uint32_t id = compact.newestId - age;
        history[id % historyBucketCount] = {id, compact.counts[age]};
      }
      compactLoaded = true;
      historyDirty = true;
      ++historyRevision;
    }
  }
  bool oldHistoryLoaded = false;
  if (!compactLoaded && historyStore.getBytesLength("histv3") ==
      sizeof(HistoryBucket) * previousHistoryBucketCount) {
    const size_t legacySize = sizeof(HistoryBucket) * previousHistoryBucketCount;
    HistoryBucket *legacy = static_cast<HistoryBucket *>(malloc(legacySize));
    if (legacy) {
      oldHistoryLoaded = historyStore.getBytes("histv3", legacy, legacySize) == legacySize;
      if (oldHistoryLoaded) {
        memset(history, 0, sizeof history);
        for (unsigned i = 0; i < previousHistoryBucketCount; ++i) {
          const HistoryBucket &bucket = legacy[i];
          if (bucket.id || bucket.count) history[bucket.id % historyBucketCount] = bucket;
        }
        historyDirty = true;
        ++historyRevision;
      }
      free(legacy);
    }
  }
  if (!compactLoaded && !oldHistoryLoaded) {
    memset(history, 0, sizeof history);
    if (historyStore.getBytesLength("histv2") ==
        sizeof(HistoryBucket) * legacyHistoryBucketCount) {
      HistoryBucket legacy[legacyHistoryBucketCount];
      if (historyStore.getBytes("histv2", legacy, sizeof legacy) == sizeof legacy) {
        for (unsigned i = 0; i < legacyHistoryBucketCount; ++i) {
          if (legacy[i].id && legacy[i].count)
            history[legacy[i].id % historyBucketCount] = legacy[i];
        }
        historyDirty = true;
        ++historyRevision;
      }
    }
  }
  historyStore.end();
  historyLastPersist = millis();
  historyNextAttempt = historyLastPersist + historyPersistIntervalMs;
  historyWriterAvailable = historyStartWriter();
#if defined(CSI_WEB_TELEMETRY) && CSI_WEB_TELEMETRY
  if (!historyWriterAvailable) historyPersistState = HistoryPersistState::UNAVAILABLE;
#endif
}

void historyMark(time_t epoch) {
  if (epoch < 1700000000) return;
  uint32_t id = uint32_t(epoch / 600);
  HistoryBucket &bucket = history[id % historyBucketCount];
  if (bucket.id != id) bucket = {id, 0};
  if (bucket.count < UINT16_MAX) ++bucket.count;
  lastMotionEpoch = epoch;
  historyDirty = true;
  ++historyRevision;
  historyChanged = true;
}

uint16_t historyCountAt(uint32_t id);

uint32_t historyToday(time_t epoch) {
  if (epoch < 1700000000) return 0;
  int64_t localEpoch = int64_t(epoch) + CSI_UTC_OFFSET_SECONDS;
  uint32_t first = uint32_t((localEpoch / 86400) * 86400 - CSI_UTC_OFFSET_SECONDS);
  uint32_t start = first / 600, end = uint32_t(epoch / 600), total = 0;
  for (uint32_t id = start; id <= end; ++id) total += historyCountAt(id);
  return total;
}

uint32_t busiestHourWeek(time_t epoch, uint8_t &hour) {
  hour = 0;
  if (epoch < 1700000000) return 0;
  uint32_t newest = uint32_t(epoch / 600);
  uint32_t hourly[24]{};
  for (unsigned i = 0; i < previousHistoryBucketCount; ++i) {
    uint32_t id = newest - i;
    int64_t localSeconds = int64_t(id) * 600 + CSI_UTC_OFFSET_SECONDS;
    uint32_t localHour = uint32_t(localSeconds / 3600 % 24);
    hourly[localHour] += historyCountAt(id);
  }
  uint32_t peak = 0;
  for (uint8_t h = 0; h < 24; ++h) {
    if (hourly[h] >= peak && hourly[h]) { peak = hourly[h]; hour = h; }
  }
  return peak;
}

void historyService(uint32_t now) {
  if (historyResultQueue) {
    HistoryPersistResult result;
    if (xQueueReceive(historyResultQueue, &result, 0) == pdTRUE) {
      historyWriteInFlight = false;
#if defined(CSI_WEB_TELEMETRY) && CSI_WEB_TELEMETRY
      historyPersistLastDurationMs = (result.durationUs + 999U) / 1000U;
      historyPersistLastBytes = result.bytesWritten;
#endif
      historyNextAttempt = now + historyPersistIntervalMs;
      if (result.success) {
        historyLastPersist = now;
        if (result.revision == historyRevision) {
          historyDirty = false;
#if defined(CSI_WEB_TELEMETRY) && CSI_WEB_TELEMETRY
          historyPersistState = HistoryPersistState::SAVED;
#endif
        } else {
#if defined(CSI_WEB_TELEMETRY) && CSI_WEB_TELEMETRY
          historyPersistState = HistoryPersistState::IDLE;
#endif
        }
      } else {
#if defined(CSI_WEB_TELEMETRY) && CSI_WEB_TELEMETRY
        ++historyPersistFailureCount;
        historyPersistState = HistoryPersistState::FAILED;
#endif
      }
    }
  }

  if (!historyDirty || historyWriteInFlight || !historyWriterAvailable ||
      int32_t(now - historyNextAttempt) < 0) return;

  makeCompactHistory(historyPendingSnapshot);
  historyPendingRevision = historyRevision;
  historyPendingLastMotion = uint64_t(lastMotionEpoch);
  uint8_t request = 1;
  if (xQueueSend(historyWriteQueue, &request, 0) == pdTRUE) {
    historyWriteInFlight = true;
#if defined(CSI_WEB_TELEMETRY) && CSI_WEB_TELEMETRY
    historyPersistState = HistoryPersistState::PENDING;
#endif
    historyNextAttempt = now + historyPersistIntervalMs;
  } else {
#if defined(CSI_WEB_TELEMETRY) && CSI_WEB_TELEMETRY
    ++historyPersistFailureCount;
    historyPersistState = HistoryPersistState::FAILED;
#endif
    historyNextAttempt = now + historyPersistIntervalMs;
  }
}

uint16_t historyCountAt(uint32_t id) {
  const HistoryBucket &bucket = history[id % historyBucketCount];
  return bucket.id == id ? bucket.count : 0;
}

uint32_t historyTotal(time_t epoch, unsigned hours) {
  if (epoch < 1700000000) return 0;
  uint32_t newest = uint32_t(epoch / 600);
  unsigned buckets = hours * 6;
  uint32_t total = 0;
  for (unsigned i = 0; i < buckets; ++i)
    total += historyCountAt(newest - i);
  return total;
}

uint16_t historyMaximum(time_t epoch, unsigned hours) {
  if (epoch < 1700000000) return 1;
  uint32_t newest = uint32_t(epoch / 600);
  unsigned buckets = hours * 6;
  uint16_t maximum = 0;
  for (unsigned i = 0; i < buckets; ++i)
    maximum = max(maximum, historyCountAt(newest - i));
  return maximum ? maximum : 1;
}
