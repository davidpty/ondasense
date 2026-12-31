#pragma once
#include "HistoryFiles.h"
#include <time.h>

#ifndef HISTORY_RETENTION_DAYS
#define HISTORY_RETENTION_DAYS 31
#endif
#ifndef HISTORY_EXPORT_ENABLED
#define HISTORY_EXPORT_ENABLED true
#endif
static_assert(HISTORY_RETENTION_DAYS >= 1 && HISTORY_RETENTION_DAYS <= 31);

namespace history {
constexpr uint32_t retention = HISTORY_RETENTION_DAYS;
constexpr uint32_t keepMinutes = retention * dayMinutes;
constexpr uint32_t minCapacity = (retention + 1) * 8 * 4096 + 16 * 4096;
enum class Status : uint8_t { Starting, Ready, MountFailed, Capacity, Failed, Resetting };
struct Statistics {
  Status status = Status::Starting;
  uint32_t total = 0, used = 0, oldest = 0, newest = 0, count = 0, corrupt = 0;
  uint32_t lastWrite = 0, failures = 0, writeUs = 0, maxWriteUs = 0;
  uint32_t today = 0, peak = 0, lastMotion = 0;
  uint8_t peakHour = 0;
  bool indexing = false;
  int32_t mountError = 0, formatError = 0;
  bool formatAttempted = false;
};
struct ViewProfile {
  uint16_t durationMinutes, alignMinutes, binMinutes, binCount, tickMinutes;
  const char *name;
};
constexpr ViewProfile viewProfiles[] = {
    {15, 5, 1, 15, 1, "15 min"}, {60, 5, 5, 12, 5, "1 hour"},
    {360, 15, 15, 24, 15, "6 hours"}, {1440, 60, 60, 24, 60, "24 hours"},
    {7 * dayMinutes, dayMinutes, 360, 28, 360, "7 days"},
    {31 * dayMinutes, dayMinutes, dayMinutes, 31, dayMinutes, "31 days"}};
struct AxisMark {
  uint16_t offsetMinutes;
  char label[8];
};
inline bool axisLabelVisible(uint8_t range, unsigned index, int localMinute) {
  switch (range) {
  case 0: return localMinute % 5 == 0;
  case 1: return localMinute % 15 == 0;
  case 2: return localMinute == 0;
  case 3: return index % 6 == 0;
  case 4: return index % 4 == 0;
  default: return index % 7 == 0 && index < 31;
  }
}
inline void axisLabel(uint8_t range, uint32_t minute, char *out, size_t size) {
  const time_t localStamp = time_t(int64_t(minute) * 60 + CSI_UTC_OFFSET_SECONDS);
  struct tm local{};
  gmtime_r(&localStamp, &local);
  const char *format = range < 2 ? "%H:%M" : range < 4 ? "%H:00" :
                       range == 4 ? "%a" : "%m/%d";
  strftime(out, size, format, &local);
}
inline unsigned axisMarks(uint8_t range, uint32_t endMinute, AxisMark *marks) {
  const auto &profile = viewProfiles[range];
  const unsigned ticks = profile.durationMinutes / profile.tickMinutes;
  const uint32_t start = endMinute - profile.durationMinutes;
  for (unsigned i = 0; i <= ticks; ++i) {
    marks[i] = {};
    marks[i].offsetMinutes = i * profile.tickMinutes;
    const uint32_t timestamp = start + marks[i].offsetMinutes;
    const int localMinute = int((int64_t(timestamp) + CSI_UTC_OFFSET_SECONDS / 60) % 60);
    if (axisLabelVisible(range, i, localMinute))
      axisLabel(range, timestamp, marks[i].label, sizeof marks[i].label);
  }
  return ticks + 1;
}
struct Query {
  Reader reader;
  uint32_t cursor = 0, end = 0;
  unsigned bin = 0;
  uint16_t binMinutes = 0, binCount = 0;
  uint8_t view = 0;
  Metric metric = Events;
  Aggregate aggregate;
  float values[maxBins]{};
  static uint32_t alignedEnd(uint32_t now, uint8_t range) {
    const uint32_t alignment = viewProfiles[range].alignMinutes;
    const int32_t offsetMinutes = CSI_UTC_OFFSET_SECONDS / 60;
    const int64_t localNow = int64_t(now) + offsetMinutes;
    return uint32_t(((localNow + alignment - 1) / alignment) * alignment - offsetMinutes);
  }
  void start(uint32_t finish, uint8_t range, Metric choice) {
    reader.clear();
    end = finish;
    view = range;
    metric = choice;
    bin = 0;
    aggregate = {};
    binMinutes = widths[view];
    binCount = bins[view];
    cursor = end - uint32_t(binMinutes) * binCount;
  }
  void startAligned(uint32_t now, uint8_t range, Metric choice) {
    const auto &profile = viewProfiles[range];
    start(alignedEnd(now, range), range, choice);
    binMinutes = profile.binMinutes;
    binCount = profile.binCount;
    cursor = end - uint32_t(binMinutes) * binCount;
  }
  void startWindow(uint32_t finish, uint8_t range, Metric choice,
                   uint16_t widthMinutes, uint16_t count) {
    start(finish, range, choice);
    binMinutes = widthMinutes;
    binCount = count;
    cursor = end - uint32_t(binMinutes) * binCount;
  }
  bool step() {
    const uint32_t cutoff = firstMinute(end, retention);
    for (int i = 0; i < 64 && cursor < end; ++i) {
      HistoryRecord record;
      if (cursor >= cutoff && reader.get(cursor, record) == Slot::Valid)
        aggregate.add(record);
      ++cursor;
      if ((end - cursor) % binMinutes == 0) {
        values[bin++] = aggregate.value(metric, binMinutes);
        aggregate = {};
      }
    }
    if (cursor < end)
      return false;
    reader.clear();
    return true;
  }
};
constexpr uint16_t noData = UINT16_MAX;
constexpr uint32_t recentBinSeconds = 15, recentWindowSeconds = 15 * 60;
constexpr unsigned maxPlotBars = recentWindowSeconds / recentBinSeconds;
struct PlotBar {
  uint32_t offsetSeconds = 0, durationSeconds = 0;
  uint16_t value = noData;
};
struct Plot {
  uint32_t end = 0, durationSeconds = 0;
  uint8_t view = 0;
  uint16_t binCount = 0;
  PlotBar bars[maxPlotBars]{};
};
struct RecentBucket {
  uint32_t start = UINT32_MAX;
  uint16_t events = 0;
  bool observed = false;
};
struct RecentSnapshot {
  RecentBucket buckets[recentWindowSeconds / recentBinSeconds]{};
  uint32_t startedAt = 0, version = 0, now = 0;
};
// Keeps only post-start 15-second event buckets; storage remains minute-based.
class RecentWindow {
  RecentBucket buckets[recentWindowSeconds / recentBinSeconds]{};
  uint32_t startedAt = 0, revision = 0;

public:
  void reset(uint32_t start) {
    for (auto &bucket : buckets) {
      bucket = {};
      bucket.start = UINT32_MAX;
    }
    startedAt = start;
    ++revision;
  }
  void advance(uint32_t epochSeconds) {
    const uint32_t start = epochSeconds / recentBinSeconds * recentBinSeconds;
    const unsigned index = (start / recentBinSeconds) %
                           (recentWindowSeconds / recentBinSeconds);
    auto &bucket = buckets[index];
    if (bucket.start != start) {
      bucket.start = start;
      bucket.events = 0;
      bucket.observed = false;
      ++revision;
    }
  }
  void record(uint32_t epochSeconds, bool event) {
    const uint32_t start = epochSeconds / recentBinSeconds * recentBinSeconds;
    const unsigned index = (start / recentBinSeconds) %
                           (recentWindowSeconds / recentBinSeconds);
    auto &bucket = buckets[index];
    if (bucket.start != start) {
      bucket.start = start;
      bucket.events = 0;
      bucket.observed = false;
      ++revision;
    }
    if (!bucket.observed) {
      bucket.observed = true;
      ++revision;
    }
    if (event && bucket.events < noData - 1) {
      ++bucket.events;
      ++revision;
    }
  }
  RecentSnapshot snapshot(uint32_t now) const {
    RecentSnapshot result;
    memcpy(result.buckets, buckets, sizeof buckets);
    result.startedAt = startedAt;
    result.version = revision;
    result.now = now;
    return result;
  }
  uint32_t startTime() const { return startedAt; }
  uint32_t version() const { return revision; }
};
// Use stored minute counts only for complete minutes before the RAM window began.
inline Plot makeRecentPlot(const Query &minutes, const RecentSnapshot &recent) {
  Plot result;
  result.view = 1;
  result.end = (recent.now + recentBinSeconds - 1) / recentBinSeconds * recentBinSeconds;
  result.durationSeconds = recentWindowSeconds;
  const uint32_t start = result.end - recentWindowSeconds;
  const uint32_t storedStartMinute = minutes.end - minutes.binCount;
  for (uint32_t at = start; at < result.end;) {
    uint32_t span = recentBinSeconds;
    uint16_t value = noData;
    const bool fullStoredMinute = at % 60 == 0 && at + 60 <= result.end &&
                                  recent.startedAt && at + 60 <= recent.startedAt;
    if (fullStoredMinute) {
      span = 60;
      const uint32_t minute = at / 60;
      if (minute >= storedStartMinute && minute - storedStartMinute < minutes.binCount) {
        const float count = minutes.values[minute - storedStartMinute];
        if (isfinite(count)) value = uint16_t(count);
      }
    } else if (recent.startedAt && at + recentBinSeconds > recent.startedAt) {
      const unsigned index = (at / recentBinSeconds) %
                             (recentWindowSeconds / recentBinSeconds);
      const auto &bucket = recent.buckets[index];
      if (bucket.start == at && bucket.observed) value = bucket.events;
    }
    auto &bar = result.bars[result.binCount++];
    bar.offsetSeconds = at - start;
    bar.durationSeconds = span;
    bar.value = value;
    at += span;
  }
  return result;
}

// The worker owns all filesystem handles. The initial index is built in
// small slices. Thereafter each minute adds one slot and ages three slots.
class Index {
  Reader reader;
  uint32_t hours[24]{};
  uint32_t cursor = 0, end = 0;
  static unsigned localHour(uint32_t minute) {
    return (int64_t(minute) * 60 + CSI_UTC_OFFSET_SECONDS) / 3600 % 24;
  }
  void adjust(Statistics &s, uint32_t minute, const HistoryRecord &r, int sign) {
    if (!r.coverage)
      return;
    if (end - minute <= dayMinutes)
      s.today += sign * r.motionCount;
    if (end - minute <= 7 * dayMinutes) {
      const unsigned hour = localHour(minute);
      hours[hour] += sign * r.motionCount;
    }
    if (sign > 0 && (r.motionSeconds || r.motionCount))
      s.lastMotion = minute * 60;
  }
  void peak(Statistics &s) {
    s.peak = 0;
    for (int h = 0; h < 24; ++h) {
      if (hours[h] >= s.peak) {
        s.peak = hours[h];
        s.peakHour = h;
      }
    }
  }

public:
  void start(Statistics &s, uint32_t finish) {
    reader.clear();
    end = finish;
    cursor = firstMinute(end, retention);
    memset(hours, 0, sizeof hours);
    s.oldest = s.newest = s.count = s.corrupt = s.today = s.peak = s.lastMotion = 0;
    s.indexing = true;
  }
  void step(Statistics &s) {
    for (unsigned i = 0; i < 64 && cursor < end; ++i, ++cursor) {
      HistoryRecord r;
      Slot slot = reader.get(cursor, r);
      if (slot == Slot::Corrupt)
        ++s.corrupt;
      if (slot == Slot::Error)
        ++s.failures;
      if (slot != Slot::Valid)
        continue;
      if (!s.count)
        s.oldest = cursor;
      ++s.count;
      s.newest = cursor;
      adjust(s, cursor, r, 1);
    }
    if (cursor == end) {
      reader.clear();
      peak(s);
      s.indexing = false;
    }
  }
  void written(Statistics &s, const Completed &item) {
    if (s.indexing || item.minute != end) {
      start(s, item.minute + 1);
      return;
    }
    HistoryRecord r;
    // Remove each expired contribution before advancing the window.
    const uint32_t ages[] = {dayMinutes, 7 * dayMinutes, keepMinutes};
    for (unsigned i = 0; i < 3; ++i) {
      if (ages[i] > keepMinutes || !s.count || end - ages[i] < s.oldest)
        continue;
      uint32_t minute = end - ages[i];
      if (reader.get(minute, r) != Slot::Valid)
        continue;
      if (i == 0)
        s.today -= r.coverage ? r.motionCount : 0;
      if (i == 1) {
        const unsigned hour = localHour(minute);
        hours[hour] -= r.coverage ? r.motionCount : 0;
      }
      if (i == 2) {
        --s.count;
        if (s.lastMotion == minute * 60)
          s.lastMotion = 0;
        s.oldest = minute + 1;
        if (s.count && reader.get(s.oldest, r) != Slot::Valid) {
          start(s, item.minute + 1);
          return;
        }
      }
    }
    reader.clear();
    ++end;
    if (!s.count)
      s.oldest = item.minute;
    s.newest = item.minute;
    ++s.count;
    if (decode(item.bytes, r))
      adjust(s, item.minute, r, 1);
    peak(s);
  }
};

} // namespace history
