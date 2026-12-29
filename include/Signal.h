#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>

struct Frame {
  uint64_t us;
  int8_t rssi;
  uint8_t channel;
  int8_t iq[128];
};

// The SDK already centers the spectrum. Compare normalized magnitudes
// on the 52 shared LLTF tones, excluding DC and the guard bands.
struct Shape {
  float bins[64]{}, reference[64]{}, previous[64]{};
  float change = 0, distance = 0, trend = 0;
  unsigned learned = 0;
  bool valid = false;
  uint64_t last = 0;
  static constexpr unsigned budget = 200;

  void reset() { *this = Shape{}; }
  bool push(const Frame &f) {
    float sum = 0;
    for (int i = 6; i <= 58; ++i) {
      if (i == 32)
        continue;
      int x = f.iq[i * 2], y = f.iq[i * 2 + 1];
      bins[i] = sqrtf(float(x * x + y * y));
      sum += bins[i];
    }
    if (sum == 0) {
      valid = false;
      return false;
    }
    bool continuous = valid && f.us > last && f.us - last < 250000;
    float delta = 0, drift = 0;
    for (int i = 6; i <= 58; ++i) {
      float a = bins[i] *= 52.f / sum;
      if (learned < budget)
        reference[i] += (a - reference[i]) / (learned + 1);
      drift += fabsf(a - reference[i]);
      delta += fabsf(a - previous[i]);
      previous[i] = a;
    }
    if (learned < budget)
      ++learned;
    float next = drift / 52;
    trend = continuous ? 0.95f * trend + 0.05f * (next - distance) : 0;
    distance = next;
    change = continuous ? delta / 52 : 0;
    valid = true;
    last = f.us;
    return true;
  }
};
