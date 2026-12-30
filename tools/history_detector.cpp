#include "core/high_accuracy_detector.h"
#include "core/lightweight_detector.h"
#include "History.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <random>

template <class Detector> void run(Detector &detector) {
  std::mt19937 rng(323);
  assert(detector.is_valid());
  unsigned evaluations = 0;
#ifdef HISTORY_HOOK
  unsigned clipped[8]{};
  float low[8], high[8]{};
  std::fill_n(low, 8, INFINITY);
#endif
  for (unsigned i = 0; i < 12000; ++i) {
    int8_t frame[128];
    const int noise = 1 + (i / 2000) * 5;
    for (auto &v : frame)
      v = 40 + int(rng() % (2 * noise + 1)) - noise;
    detector.set_packet_timestamp_us(uint64_t(i) * 10000);
    detector.process_packet(frame, sizeof frame);
    if (i % 25)
      continue;
    detector.update_state();
    if (!detector.is_ready())
      continue;
    ++evaluations;
    const float score = detector.get_motion_metric();
    assert(score >= 0 && score <= 1);
    printf("%a %d\n", double(score), int(detector.get_state()));
#ifdef HISTORY_HOOK
    float values[8], expected[8];
    unsigned count = detector.history_inputs(values);
    if constexpr (std::is_same_v<Detector, espectre::HighAccuracyDetector>) {
      assert(count == 8);
      std::copy_n(detector.history_values, 8, expected);
    } else {
      assert(count == 2);
      expected[0] = detector.get_turb_iqr_over_mean_aggr();
      expected[1] = detector.get_turb_autocorr();
    }
    for (unsigned j = 0; j < count; ++j) {
      assert(values[j] == expected[j] && std::isfinite(values[j]));
      low[j] = std::min(low[j], values[j]);
      high[j] = std::max(high[j], values[j]);
      uint8_t flags = 0;
      history::quantize(history::transform(j, values[j]), j == 1 ? -1.f : 0.f,
                        history::scales[j].upper, flags);
      if (flags)
        ++clipped[j];
    }
#endif
  }
  assert(evaluations);
#ifdef HISTORY_HOOK
  fprintf(stderr, "%s %u evaluations\n", detector.get_name(), evaluations);
  for (unsigned i = 0; i < 8; ++i)
    if (std::isfinite(low[i]))
      fprintf(stderr, "%u: %.4f..%.4f clipped %u\n", i, low[i], high[i], clipped[i]);
#endif
}

int main() {
  espectre::LightweightDetector lightweight;
  espectre::HighAccuracyDetector accurate;
  run(lightweight);
  run(accurate);
}
