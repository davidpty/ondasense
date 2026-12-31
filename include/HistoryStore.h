#pragma once
#include <Arduino.h>
#include <esp_littlefs.h>
#include <esp_timer.h>
#include <esp_partition.h>
#include <esp_sntp.h>
#include <sys/time.h>
#include <atomic>
#include "HistoryQuery.h"
#ifdef CYD
#include <lwip/sockets.h>
#include <WiFi.h>
#endif

namespace history {
struct EvaluationCapture {
  int64_t timestampUs = 0;
  float score = 0, threshold = 0, inputs[8]{};
  int8_t rssi = -128;
  uint8_t count = 0;
  bool ready = false, motion = false, highAccuracy = false;
};
constexpr unsigned evaluationCaptureDepth = 32;
static EvaluationCapture evaluationCaptureQueue[evaluationCaptureDepth];
static uint8_t evaluationCaptureHead = 0, evaluationCaptureTail = 0,
               evaluationCaptureCount = 0;
static std::atomic<bool> evaluationCaptureEnabled{false};
static uint32_t evaluationCaptureDropped = 0, evaluationCaptureReportedDrops = 0;

inline void enableEvaluationCapture(bool enabled) {
  evaluationCaptureEnabled.store(enabled, std::memory_order_release);
  if (enabled) {
    evaluationCaptureHead = evaluationCaptureTail = evaluationCaptureCount = 0;
    evaluationCaptureDropped = evaluationCaptureReportedDrops = 0;
  }
}

inline bool popEvaluationCapture(EvaluationCapture &sample) {
  if (!evaluationCaptureCount) return false;
  sample = evaluationCaptureQueue[evaluationCaptureTail];
  evaluationCaptureTail = (evaluationCaptureTail + 1) % evaluationCaptureDepth;
  --evaluationCaptureCount;
  return true;
}

inline void drainEvaluationCapture() {
  if (!evaluationCaptureEnabled.load(std::memory_order_acquire)) return;
  EvaluationCapture sample;
  for (unsigned drained = 0; drained < 16 && popEvaluationCapture(sample); ++drained) {
    Serial.printf("D,%lld,%s,%u,%u,%.7g,%.7g,%d,%u",
                  static_cast<long long>(sample.timestampUs),
                  sample.highAccuracy ? "HA" : "LW", sample.ready ? 1 : 0,
                  sample.motion ? 1 : 0,
                  sample.score, sample.threshold, int(sample.rssi), sample.count);
    for (unsigned i = 0; i < 8; ++i) {
      Serial.print(',');
      if (i < sample.count) Serial.print(sample.inputs[i], 7);
    }
    Serial.println();
  }
  if (evaluationCaptureDropped != evaluationCaptureReportedDrops) {
    evaluationCaptureReportedDrops = evaluationCaptureDropped;
    Serial.printf("D_DROP,%lu\n", static_cast<unsigned long>(evaluationCaptureDropped));
  }
}

static portMUX_TYPE recentLock = portMUX_INITIALIZER_UNLOCKED;
static RecentWindow recentWindow;

inline void resetRecent(uint32_t startedAt) {
  portENTER_CRITICAL(&recentLock);
  recentWindow.reset(startedAt);
  portEXIT_CRITICAL(&recentLock);
}

inline void recordRecentSample(uint32_t epochSeconds, bool event) {
  portENTER_CRITICAL(&recentLock);
  recentWindow.record(epochSeconds, event);
  portEXIT_CRITICAL(&recentLock);
}

inline void advanceRecent(uint32_t epochSeconds) {
  portENTER_CRITICAL(&recentLock);
  recentWindow.advance(epochSeconds);
  portEXIT_CRITICAL(&recentLock);
}

inline RecentSnapshot recentSnapshot() {
  const uint32_t now = time(nullptr);
  portENTER_CRITICAL(&recentLock);
  RecentSnapshot result = recentWindow.snapshot(now);
  portEXIT_CRITICAL(&recentLock);
  return result;
}

inline uint32_t recentStartTime() {
  portENTER_CRITICAL(&recentLock);
  const uint32_t result = recentWindow.startTime();
  portEXIT_CRITICAL(&recentLock);
  return result;
}

inline uint32_t currentRecentVersion() {
  portENTER_CRITICAL(&recentLock);
  const uint32_t result = recentWindow.version();
  portEXIT_CRITICAL(&recentLock);
  return result;
}

static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static Statistics published;
static Plot screenPlot;
static std::atomic<uint32_t> clockMinute{0}, droppedWrites{0}, droppedSamples{0};
static std::atomic<uint8_t> requestedView{0};
static uint32_t plotRevision = 0;
static std::atomic<uint32_t> syncCount{0};
static std::atomic<bool> allowExpiry{false};
static std::atomic<bool> resetRequested{false};
static QueueHandle_t writes = nullptr;
static uint32_t lastLiveMotion = 0;
static Sample pending[16];
static unsigned pendingCount = 0;
static bool lostSamples = false;
static void enqueue(const Completed &item) {
  if (!writes || xQueueSend(writes, &item, 0) != pdTRUE)
    ++droppedWrites;
}
static Recorder recorder(enqueue);

inline Statistics statistics() {
  portENTER_CRITICAL(&lock);
  Statistics result = published;
  portEXIT_CRITICAL(&lock);
  result.failures += droppedWrites.load();
  return result;
}

inline uint32_t plotVersion() {
  portENTER_CRITICAL(&lock);
  uint32_t end = plotRevision;
  portEXIT_CRITICAL(&lock);
  return end;
}

inline void requestPlot(uint8_t view, Plot &output) {
  requestedView = view;
  portENTER_CRITICAL(&lock);
  output = screenPlot;
  portEXIT_CRITICAL(&lock);
}

inline void publish(const Statistics &stats) {
  portENTER_CRITICAL(&lock);
  if (published.status != stats.status) ++plotRevision;
  published = stats;
  portEXIT_CRITICAL(&lock);
}

inline void reset() {
  recorder.reset();
  pendingCount = 0;
  clockMinute = 0;
  lastLiveMotion = 0;
  resetRecent(0);
  resetRequested = true;
}

} // namespace history
#ifdef CYD
#include "HistoryTransfer.h"
#endif

namespace history {
static const esp_partition_t *historyPartition() {
  auto *partition = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
                                             ESP_PARTITION_SUBTYPE_DATA_SPIFFS, "spiffs");
  return partition && partition->address == 0x290000 && partition->size == 0x160000
             ? partition : nullptr;
}

// Only a completely erased partition is safe to provision automatically.
// A failed read or even one programmed byte rules out initialization.
static bool blankPartition(const esp_partition_t *partition) {
  uint8_t bytes[512];
  for (size_t offset = 0; offset < partition->size; offset += sizeof bytes) {
    if (esp_partition_read(partition, offset, bytes, sizeof bytes) != ESP_OK ||
        !erasedBlock(bytes, sizeof bytes))
      return false;
    if ((offset + sizeof bytes) % 16384 == 0) vTaskDelay(1);
  }
  return true;
}

static void storageTask(void *) {
  Statistics stats;
  Index index;
  const auto *partition = historyPartition();
  bool mounted = false;
  uint32_t lastDay = 0, pendingEnd = 0, retryAt = 0;
  Completed item{};
  bool retry = false;
#ifdef CYD
  Query plot;
  uint8_t activeView = 0;
  uint32_t plotted = 0, plottedRecent = UINT32_MAX, activeRecentVersion = 0;
  RecentSnapshot activeRecent;
#endif
  for (;;) {
    if (stats.status == Status::Starting) {
      esp_vfs_littlefs_conf_t options{};
      options.base_path = "/littlefs";
      options.partition = partition;
      options.grow_on_mount = true;
      stats.mountError = partition ? esp_vfs_littlefs_register(&options) : ESP_ERR_NOT_FOUND;
      if (partition && stats.mountError == ESP_FAIL &&
          !esp_littlefs_partition_mounted(partition) && blankPartition(partition)) {
        stats.formatAttempted = true;
        stats.formatError = esp_littlefs_format_partition(partition);
        if (stats.formatError == ESP_OK)
          stats.mountError = esp_vfs_littlefs_register(&options);
        else
          ++stats.failures;
      }
      if (!partition) {
        stats.status = Status::Capacity;
      } else if (stats.mountError != ESP_OK) {
        stats.status = Status::MountFailed;
      } else {
        mounted = true;
        size_t total = 0, used = 0;
        stats.mountError = esp_littlefs_partition_info(partition, &total, &used);
        stats.total = total;
        stats.used = used;
        if (stats.total < minCapacity)
          stats.status = Status::Capacity;
        else if (mkdir(HISTORY_ROOT, 0700) && errno != EEXIST)
          stats.status = Status::Failed;
        else
          stats.status = Status::Ready;
      }
      publish(stats);
    }
    const uint32_t now = clockMinute.load();
    if (resetRequested.exchange(false)) {
      stats.status = Status::Resetting;
      publish(stats);
      retry = false;
      retryAt = 0;
      xQueueReset(writes);
      index.start(stats, now);
#ifdef CYD
      cancelTransfer();
      plot.reader.clear();
      activeView = 0;
      plotted = 0;
      plottedRecent = UINT32_MAX;
      portENTER_CRITICAL(&lock);
      screenPlot = {};
      ++plotRevision;
      portEXIT_CRITICAL(&lock);
#endif
      if (mounted && stats.total >= minCapacity && removeDays(0, true)) {
        stats = {};
        stats.status = Status::Ready;
        size_t total = 0, used = 0;
        esp_littlefs_partition_info(partition, &total, &used);
        stats.total = total;
        stats.used = used;
        index.start(stats, now);
        pendingEnd = now;
        lastDay = 0;
      } else {
        stats.status = Status::Failed;
        ++stats.failures;
      }
      publish(stats);
    }
    if (!mounted || stats.status == Status::Capacity) {
      if (xQueueReceive(writes, &item, 0) == pdTRUE)
        ++droppedWrites;
      vTaskDelay(pdMS_TO_TICKS(100));
      continue;
    }
    if (now && !pendingEnd) {
      index.start(stats, now);
      pendingEnd = now;
      publish(stats);
    }
    if (!retry)
      retry = xQueueReceive(writes, &item, 0) == pdTRUE;
    if (retry && (!retryAt || int32_t(millis() - retryAt) >= 0)) {
      retryAt = 0;
      const int64_t started = esp_timer_get_time();
      const uint32_t day = item.minute / dayMinutes;
      if (day != lastDay && item.minute + 1 == now && allowExpiry.load() &&
          !(item.bytes[16] & Clock)) {
        if (!removeDays(firstMinute(now, retention)))
          ++stats.failures;
        else
          lastDay = day;
      }
      const Result result = append(item);
      stats.writeUs = esp_timer_get_time() - started;
      if (stats.writeUs > stats.maxWriteUs)
        stats.maxWriteUs = stats.writeUs;
      size_t used = 0;
      size_t total = 0;
      if (esp_littlefs_partition_info(partition, &total, &used) == ESP_OK)
        stats.used = used;
      if (result == Result::Written) {
        stats.lastWrite = time(nullptr);
        stats.status = Status::Ready;
        index.written(stats, item);
        pendingEnd = item.minute + 1;
        retry = false;
      } else {
        ++stats.failures;
        stats.status = Status::Failed;
        retry = result == Result::Error;
        if (retry)
          retryAt = millis() + 30000;
        else {
          // A corrected clock can revisit an already committed slot.
          // Keep the original record and refresh the visible window.
          if (pendingEnd != now) {
            index.start(stats, now);
            pendingEnd = now;
          }
        }
      }
      publish(stats);
    }
    bool busy = false;
#ifdef CYD
    busy = transferStep();
    const uint8_t view = requestedView.load();
    if (activeView && activeView != view) {
      plot.reader.clear();
      activeView = 0;
    }
    const uint32_t recentVersion = currentRecentVersion();
    if (view && now && !activeView &&
        (view != screenPlot.view || plotted != now ||
         (view == 1 && plottedRecent != recentVersion))) {
      activeView = view;
      if (view == 1) {
        plot.startWindow(now, 0, Events, 1, 15);
        activeRecent = recentSnapshot();
        activeRecentVersion = activeRecent.version;
      } else {
        plot.startAligned(now, view - 1, Events);
      }
    }
    if (activeView) {
      busy = true;
      if (plot.step()) {
        Plot result;
        if (activeView == 1) {
          result = makeRecentPlot(plot, activeRecent);
        } else {
          result.view = activeView;
          result.end = plot.end * 60;
          result.durationSeconds = uint32_t(plot.binCount) * plot.binMinutes * 60;
          result.binCount = plot.binCount;
          for (unsigned i = 0; i < plot.binCount; ++i) {
            auto &bar = result.bars[i];
            const float x = plot.values[i];
            bar.offsetSeconds = i * uint32_t(plot.binMinutes) * 60;
            bar.durationSeconds = uint32_t(plot.binMinutes) * 60;
            bar.value = !isfinite(x) ? noData : x >= noData ? noData - 1 : uint16_t(x);
          }
        }
        portENTER_CRITICAL(&lock);
        screenPlot = result;
        ++plotRevision;
        portEXIT_CRITICAL(&lock);
        plotted = now;
        plottedRecent = activeRecentVersion;
        activeView = 0;
      }
    }
#endif
    if (pendingEnd && stats.indexing) {
      index.step(stats);
      publish(stats);
      busy = true;
    }
    vTaskDelay(busy ? 1 : pdMS_TO_TICKS(50));
  }
}

inline void begin() {
  esp_sntp_set_time_sync_notification_cb([](timeval *) { ++syncCount; });
  recorder.mark(Restart);
  writes = xQueueCreate(8, sizeof(Completed));
  if (!writes || xTaskCreate(storageTask, "history", 8192, nullptr, 1, nullptr) != pdPASS) {
    if (writes)
      vQueueDelete(writes);
    writes = nullptr;
    published.status = Status::Failed;
  }
}

inline void service(bool ready, bool calibrating, bool connected, uint32_t intervalMs) {
  const int64_t now = esp_timer_get_time();
  static int64_t lastCheck = 0;
  static uint32_t lastSync = 0;
  const uint32_t sync = syncCount.load();
  if (!sync) {
    lostSamples = false;
    pendingCount = 0;
    return;
  }
  if (sync != lastSync || now - lastCheck >= 1000000 || !recorder.activeMinute()) {
    timeval tv{};
    gettimeofday(&tv, nullptr);
    const int64_t utc = int64_t(tv.tv_sec) * 1000000 + tv.tv_usec;
    const bool correction = recorder.sync(now, utc);
    if (correction || !recentStartTime()) resetRecent(uint32_t(utc / 1000000));
    if (correction) {
      allowExpiry = false;
      lastLiveMotion = 0;
      pendingCount = 0;
    } else if (sync != lastSync) {
      allowExpiry = true;
    }
    lastSync = sync;
    lastCheck = now;
  }
  if (recorder.activeMinute())
    advanceRecent(uint32_t(recorder.wallTime(now) / 1000000));
  if (calibrating)
    recorder.mark(Calibration);
  if (!connected)
    recorder.mark(Offline);
  if (!ready || calibrating || !connected || lostSamples) {
    recorder.invalidate(lostSamples ? Dropped : Missing);
  } else {
    for (unsigned i = 0; i < pendingCount; ++i) {
      const Sample &s = pending[i];
      if (s.timestamp > now || now - s.timestamp > int64_t(intervalMs) * 2000) {
        recorder.invalidate(Missing);
        continue;
      }
      bool accepted = false;
      const bool event = recorder.sample(s, intervalMs * 1000, &accepted);
      if (accepted)
        recordRecentSample(uint32_t(recorder.wallTime(s.timestamp) / 1000000), event);
      if (event)
        lastLiveMotion = recorder.wallTime(s.timestamp) / 1000000;
    }
  }
  lostSamples = false;
  pendingCount = 0;
  // Admission may lag packet arrival. Leave room for the next batch
  // before advancing the clock past a packet still in the CSI queue.
  if (!ready || !connected || calibrating)
    recorder.advance(now);
  else
    recorder.advance(now - int64_t(intervalMs) * 2000);
  if (clockMinute.load() != recorder.activeMinute())
    clockMinute = recorder.activeMinute();
}
} // namespace history

namespace espectre {
void history_evaluation(int64_t timestamp, bool ready, bool motion, float score,
                        float threshold, int8_t rssi, bool highAccuracy,
                        const float *values, unsigned count) {
  if (history::evaluationCaptureEnabled.load(std::memory_order_acquire)) {
    if (history::evaluationCaptureCount == history::evaluationCaptureDepth) {
      ++history::evaluationCaptureDropped;
    } else {
      auto &capture = history::evaluationCaptureQueue[history::evaluationCaptureHead];
      capture.timestampUs = timestamp;
      capture.ready = ready;
      capture.motion = motion;
      capture.score = score;
      capture.threshold = threshold;
      capture.rssi = rssi;
      capture.highAccuracy = highAccuracy;
      capture.count = count <= 8 ? count : 0;
      memset(capture.inputs, 0, sizeof capture.inputs);
      if (capture.count) memcpy(capture.inputs, values, capture.count * sizeof(float));
      history::evaluationCaptureHead =
          (history::evaluationCaptureHead + 1) % history::evaluationCaptureDepth;
      ++history::evaluationCaptureCount;
    }
  }
  if (history::pendingCount == 16) {
    history::lostSamples = true;
    ++history::droppedSamples;
    return;
  }
  auto &sample = history::pending[history::pendingCount++];
  sample.timestamp = timestamp;
  sample.motion = motion;
  sample.score = score;
  sample.rssi = rssi;
  sample.count = count;
  if (count && count <= 8)
    memcpy(sample.inputs, values, count * sizeof(float));
}
} // namespace espectre

#ifdef CYD
static bool historyChanged = false;
inline time_t lastMotionEpoch() {
  return history::lastLiveMotion ? history::lastLiveMotion : history::statistics().lastMotion;
}
inline uint32_t busiestHourWeek(time_t, uint8_t &hour) {
  auto s = history::statistics();
  hour = s.peakHour;
  return s.peak;
}
#endif
