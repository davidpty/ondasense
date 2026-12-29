#pragma once

constexpr unsigned liveTraceSamples = 300;
constexpr unsigned liveTraceValueMax = 144;
uint8_t trace[liveTraceSamples]{};
unsigned pos = 0;
uint32_t lastLiveTraceAt = 0;

void liveTraceBegin() {
  memset(trace, 0, sizeof trace);
  pos = 0;
  lastLiveTraceAt = 0;
}

void liveTraceSample(uint32_t now, const Reading &sample) {
  if (!lastLiveTraceAt) lastLiveTraceAt = now - 100;
  unsigned steps = (now - lastLiveTraceAt) / 100;
  if (!steps) return;
  if (steps > liveTraceSamples) {
    steps = liveTraceSamples;
    lastLiveTraceAt = now;
  } else {
    lastLiveTraceAt += steps * 100;
  }
  const uint8_t value = sample.ready
      ? 1 + int(fminf(liveTraceValueMax - 1, fmaxf(0.f, sample.score) *
                                               (liveTraceValueMax - 1)))
      : 0;
  while (steps--) trace[pos++ % liveTraceSamples] = value;
}
