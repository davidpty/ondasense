#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <stddef.h>
#include <math.h>
#include <string.h>

namespace history {
constexpr uint8_t formatVersion = 1, quantizationVersion = 1, unavailable = 255;
constexpr uint32_t dayMinutes = 1440;
constexpr int64_t minuteUs = 60000000;
enum Flag : uint8_t {
  Calibration = 1,
  Offline = 2,
  Restart = 4,
  Clock = 8,
  Configuration = 16,
  High = 32,
  Saturated = 64,
  Legacy = 128
};
enum Quality : uint8_t { Mixed = 1, Missing = 2, Dropped = 4, Partial = 8, UnknownStart = 16 };

struct HistoryRecord {
  uint8_t motionCount, motionSeconds, peakProbability, averageProbability;
  uint8_t turbulence, autocorrelation, zeroCrossingRate, displacementRatio;
  uint8_t channelSpread, innovationEnergy, excessPath, kendallLag;
  int8_t averageRssi;
  uint8_t rssiVariation, environmentalBaseline, coverage, flags, quality;
  uint16_t crc16;
};
static_assert(sizeof(HistoryRecord) == 20 && offsetof(HistoryRecord, crc16) == 18);
constexpr unsigned recordSize = 20, headerSize = 32;
using Bytes = uint8_t[recordSize];

inline uint16_t crc(const uint8_t *data, size_t length) {
  uint16_t value = 0xffff;
  while (length--) {
    value ^= uint16_t(*data++) << 8;
    for (int bit = 0; bit < 8; ++bit)
      value = (value << 1) ^ ((value & 0x8000) ? 0x1021 : 0);
  }
  return value;
}

inline void putCrc(uint8_t *data, size_t length) {
  const uint16_t value = crc(data, length - 2);
  data[length - 2] = value;
  data[length - 1] = value >> 8;
}

inline bool validCrc(const uint8_t *data, size_t length) {
  return crc(data, length - 2) == (data[length - 2] | (data[length - 1] << 8));
}

inline void header(uint32_t day, uint8_t *out) {
  memset(out, 0, headerSize);
  memcpy(out, "ONDA", 4);
  out[4] = formatVersion;
  out[5] = quantizationVersion;
  out[6] = headerSize;
  out[7] = recordSize;
  for (unsigned i = 0; i < 4; ++i)
    out[8 + i] = day >> (8 * i);
  out[12] = 3;
  out[13] = 2;
  out[14] = 3;
  out[15] = 1; // OndaSense measurement integration revision
  putCrc(out, headerSize);
}

inline bool validHeader(uint32_t day, const uint8_t *data) {
  uint8_t expected[headerSize];
  header(day, expected);
  return memcmp(data, expected, headerSize) == 0;
}

inline void encode(const HistoryRecord &r, uint8_t *out) {
  const uint8_t fields[] = {r.motionCount,
                            r.motionSeconds,
                            r.peakProbability,
                            r.averageProbability,
                            r.turbulence,
                            r.autocorrelation,
                            r.zeroCrossingRate,
                            r.displacementRatio,
                            r.channelSpread,
                            r.innovationEnergy,
                            r.excessPath,
                            r.kendallLag,
                            uint8_t(r.averageRssi),
                            r.rssiVariation,
                            r.environmentalBaseline,
                            r.coverage,
                            r.flags,
                            r.quality};
  memcpy(out, fields, sizeof fields);
  putCrc(out, recordSize);
}

inline bool decode(const uint8_t *b, HistoryRecord &r) {
  if (!validCrc(b, recordSize) || b[1] > 60 || b[15] > 100)
    return false;
  r = {b[0],
       b[1],
       b[2],
       b[3],
       b[4],
       b[5],
       b[6],
       b[7],
       b[8],
       b[9],
       b[10],
       b[11],
       int8_t(int(b[12] ^ 128) - 128),
       b[13],
       b[14],
       b[15],
       b[16],
       b[17],
       uint16_t(b[18] | b[19] << 8)};
  return true;
}

// Version 1 freezes the 3.2.3 model's log scales and the positive
// six-standard-deviation limits in its transformed space. Bounded rates
// use their natural ranges. The same physical units apply to both modes.
struct Scale {
  float logScale, upper;
};
constexpr Scale scales[] = {{0.163057148f, 0.619058907f + 6 * 0.409672976f},
                            {0, 1},
                            {0, 1},
                            {0.487164617f, 1.24240279f + 6 * 0.23176907f},
                            {0, 1},
                            {0.00486645009f, 0.190627187f + 6 * 0.386484027f},
                            {0.0126427133f, 0.374663502f + 6 * 0.406640738f},
                            {0, 1}};

inline float transform(unsigned index, float x) {
  if (!isfinite(x) || (index != 1 && x < 0))
    return NAN;
  const auto scale = scales[index];
  return scale.logScale ? log1pf(x / scale.logScale) : x;
}

inline uint8_t quantize(float x, float lower, float upper, uint8_t &flags) {
  if (!isfinite(x))
    return unavailable;
  if (x < lower || x > upper)
    flags |= Saturated;
  return uint8_t(lroundf(254 * (fmaxf(lower, fminf(x, upper)) - lower) / (upper - lower)));
}

inline float feature(unsigned i, uint8_t code) {
  if (code == unavailable)
    return NAN;
  const auto scale = scales[i];
  const float lower = i == 1 ? -1.f : 0.f;
  const float x = lower + (scale.upper - lower) * code / 254.f;
  return scale.logScale ? scale.logScale * expm1f(x) : x;
}

struct Sample {
  int64_t timestamp;
  float score;
  float inputs[8];
  int8_t rssi;
  uint8_t count;
  bool motion;
};

struct Mean {
  float value = 0;
  uint32_t weight = 0;
  void add(float x, uint32_t us) {
    weight += us;
    value += (x - value) * (float(us) / weight);
  }
};

struct Minute {
  uint32_t events = 0, movingUs = 0;
  uint8_t flags = 0, quality = 0;
  float peak = 0;
  Mean score, idle, inputs[8], rssi;
  float rssiM2 = 0;
  void add(const Sample &s, uint32_t us) {
    if (!us)
      return;
    if (score.weight && bool(flags & High) != (s.count == 8))
      quality |= Mixed;
    if (s.count == 8)
      flags |= High;

    peak = fmaxf(peak, s.score);
    score.add(s.score, us);
    if (s.motion) {
      movingUs += us;
      for (unsigned i = 0; i < s.count; ++i) {
        float x = transform(i, s.inputs[i]);
        if (isfinite(x))
          inputs[i].add(x, us);
      }
    } else
      idle.add(s.score, us);
    if (s.rssi < 0 && s.rssi != INT8_MIN) {
      float diff = s.rssi - rssi.value;
      rssi.add(s.rssi, us);
      rssiM2 += us * diff * (s.rssi - rssi.value);
    }
  }

  uint8_t coverage() const {
    if (!score.weight)
      return 0;
    if (score.weight >= minuteUs)
      return 100;
    const uint8_t value = (score.weight + 300000) / 600000;
    return value ? value : 1;
  }
  HistoryRecord finish() const {
    HistoryRecord r{};
    r.flags = flags;
    r.quality = quality;
    // A small backward wall-clock correction can stretch a UTC minute.
    if (events > 254 || score.weight > minuteUs || movingUs > minuteUs)
      r.flags |= Saturated;
    r.motionCount = events > 254 ? 254 : events;
    r.motionSeconds = movingUs >= minuteUs ? 60 : (movingUs + 500000) / 1000000;
    r.coverage = coverage();
    if (score.weight < minuteUs)
      r.quality |= Partial;
    const bool comparable = score.weight && !(quality & Mixed);
    r.peakProbability = comparable ? quantize(peak, 0, 1, r.flags) : unavailable;
    r.averageProbability = comparable ? quantize(score.value, 0, 1, r.flags) : unavailable;
    r.environmentalBaseline =
        comparable && idle.weight ? quantize(idle.value, 0, 1, r.flags) : unavailable;
    r.averageRssi = rssi.weight ? int8_t(lroundf(rssi.value)) : INT8_MIN;
    r.rssiVariation = rssi.weight ? quantize(sqrtf(fmaxf(0, rssiM2 / rssi.weight)), 0, 127, r.flags)
                                  : unavailable;
    uint8_t codes[8];
    for (unsigned i = 0; i < 8; ++i)
      codes[i] = comparable && inputs[i].weight
                     ? quantize(inputs[i].value, i == 1 ? -1.f : 0.f, scales[i].upper, r.flags)
                     : unavailable;
    r.turbulence = codes[0];
    r.autocorrelation = codes[1];
    r.zeroCrossingRate = codes[2];
    r.displacementRatio = codes[3];
    r.channelSpread = codes[4];
    r.innovationEnergy = codes[5];
    r.excessPath = codes[6];
    r.kendallLag = codes[7];
    return r;
  }
};

struct Completed {
  uint32_t minute;
  Bytes bytes;
};

// The caller supplies paired UTC and monotonic readings. Only a fresh
// evaluation can extend validity. Polling splits time but never adds samples.
class Recorder {
  Minute current;
  Sample previous{};
  int64_t cursor = 0, offset = 0, expires = 0;
  uint32_t minute = 0;
  bool known = false;
  void (*emit)(const Completed &);

public:
  explicit Recorder(void (*sink)(const Completed &)) : emit(sink) {}
  uint32_t activeMinute() const { return minute; }
  uint8_t coverage() const { return current.coverage(); }
  void mark(uint8_t flags) { current.flags |= flags; }
  int64_t wallTime(int64_t timestamp) const { return timestamp + offset; }
  void invalidate(uint8_t quality = Missing) {
    current.quality |= quality;
    known = false;
  }
  void reset() {
    current = {};
    known = false;
    minute = 0;
    cursor = 0;
  }
  bool sync(int64_t now, int64_t utc) {
    if (utc < 1700000000LL * 1000000 || utc >= 4102444800LL * 1000000) {
      if (minute)
        reset();
      return false;
    }
    const int64_t nextOffset = utc - now;
    const bool correction = minute && (llabs(nextOffset - offset) >= 1000000 || now < cursor);
    if (!minute || correction) {
      if (correction) {
        current = {};
        current.flags = Clock;
      }
      known = false;
      minute = utc / minuteUs;
      cursor = now;
    }
    offset = nextOffset;
    return correction;
  }
  void advance(int64_t now) {
    if (!minute || now <= cursor)
      return;
    while (cursor < now) {
      int64_t boundary = (int64_t(minute) + 1) * minuteUs - offset;
      if (boundary < cursor)
        boundary = cursor;
      int64_t end = now < boundary ? now : boundary;
      if (known) {
        const int64_t validEnd = expires < end ? expires : end;
        if (validEnd > cursor)
          current.add(previous, validEnd - cursor);
        if (end > expires)
          invalidate();
      }
      cursor = end;
      if (end == boundary) {
        Completed record{minute, {}};
        encode(current.finish(), record.bytes);
        emit(record);
        ++minute;
        current = {};
        if (now - cursor >= minuteUs) {
          minute = (now + offset) / minuteUs;
          cursor = int64_t(minute) * minuteUs - offset;
          invalidate();
        }
      }
    }
  }
  bool sample(const Sample &s, uint32_t intervalUs, bool *accepted = nullptr) {
    if (accepted)
      *accepted = false;
    if (!minute || s.timestamp < cursor || !intervalUs ||
        (known && s.timestamp == previous.timestamp))
      return false;
    advance(s.timestamp);
    if ((s.count != 2 && s.count != 8) || !isfinite(s.score) || s.score < 0 || s.score > 1) {
      invalidate();
      return false;
    }
    if (!known)
      current.quality |= UnknownStart;
    const bool event = known && !previous.motion && s.motion;
    if (event)
      ++current.events;
    if (accepted)
      *accepted = true;
    previous = s;
    known = true;
    // An evaluation occurs on the first admitted packet after the cadence
    // deadline. Allow one quarter of a tick for packet scheduling jitter.
    expires = s.timestamp + intervalUs + intervalUs / 4;
    return event;
  }
};

constexpr uint16_t widths[] = {1, 5, 10, 60, 360};
constexpr uint16_t bins[] = {60, 72, 144, 168, 124};
constexpr unsigned maxBins = 168;
enum Metric : uint8_t { Events, Duration, Peak, Average, Coverage };

struct Aggregate {
  uint32_t events = 0, seconds = 0, weighted = 0, coverage = 0;
  uint8_t peak = 0, modes = 0;
  void add(const HistoryRecord &r) {
    if (!r.coverage)
      return;
    coverage += r.coverage;
    events += r.motionCount;
    seconds += r.motionSeconds;
    modes |= (r.flags & High) ? 2 : 1;
    if (r.quality & Mixed || r.averageProbability == unavailable ||
        r.peakProbability == unavailable)
      modes = 3;
    else {
      weighted += r.averageProbability * r.coverage;
      if (r.peakProbability > peak)
        peak = r.peakProbability;
    }
  }
  float value(Metric metric, unsigned minutes) const {
    if (!coverage)
      return NAN;
    switch (metric) {
    case Events:
      return events;
    case Duration:
      return seconds;
    case Peak:
      return modes == 3 ? NAN : peak * 100.f / 254;
    case Average:
      return modes == 3 ? NAN : weighted * 100.f / (coverage * 254);
    case Coverage:
      return float(coverage) / minutes;
    }
    return NAN;
  }
};
} // namespace history
