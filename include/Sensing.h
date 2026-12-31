#pragma once
#include <Arduino.h>
#ifndef BASELINE
#include <ESPectre.h>
#include <Preferences.h>
#include "RawCapture.h"
#endif

struct Reading {
  bool ready = false, motion = false, high = false, calibrating = false;
  float score = 0, threshold = 0, generated = 0, received = 0, accepted = 0,
        admitted = 0, fill = 0;
  uint32_t drops = 0, packets = 0, target = 0;
#if defined(CSI_WEB_TELEMETRY) && CSI_WEB_TELEMETRY
  float dropPps = 0, filteredPps = 0, hwErrorPps = 0, missingPps = 0,
        stalePps = 0, runtimeLoadPct = 0;
  uint32_t queueDepth = 0, queueCapacity = 0, runtimeLoopMaxUs = 0;
#endif
  int hits = 0;
};

class Sensing {
#ifndef BASELINE
  ESPectre sensor;
  Preferences settings;
  float manualThreshold = 0;
  bool restoreManualThresholdAfterBootCalibration = false;
#endif
  bool active = false;

public:
  bool begin() {
#ifndef BASELINE
    settings.begin("motion", false);
    manualThreshold = settings.getFloat("manualTrip", 0.f);
    restoreManualThresholdAfterBootCalibration = manualThreshold > 0.f && manualThreshold <= 1.f;
    uint8_t defaultHits = 3;
    uint8_t savedHits = settings.getUChar("motionHits", defaultHits);
    sensor.config().motion_on_hits = savedHits >= 1 && savedHits <= 20 ? savedHits : defaultHits;
#if CSI_HIGH_ACCURACY_MODE
    sensor.config().detection_algorithm = espectre::DetectionAlgorithm::HIGH_ACCURACY;
#else
    sensor.config().detection_algorithm = espectre::DetectionAlgorithm::LIGHTWEIGHT;
#endif
    if (restoreManualThresholdAfterBootCalibration)
      sensor.config().threshold = manualThreshold;
    sensor.onFault([](const char *s) { Serial.printf("# fault %s\n", s); });
    active = sensor.begin();
#else
    active = true;
#endif
    return active;
  }
  void end() {
#ifndef BASELINE
    if (active)
      sensor.end();
#endif
    active = false;
  }
  void poll() {
#ifndef BASELINE
    if (active)
      sensor.loop();
#endif
  }
#ifndef BASELINE
  bool ready() const { return active && sensor.ready(); }
  bool calibrating() { return active && sensor.runtime().snapshot().calibrating; }
  uint32_t intervalMs() { return sensor.runtime().effective_config().evaluation_interval_ms; }
  bool startRawCapture() {
    if (!active) return false;
    raw_capture::beginSession();
    return sensor.runtime().start_raw_collection(raw_capture::enqueue, nullptr);
  }
  bool stopRawCapture() {
    return active && sensor.runtime().stop_raw_collection();
  }
  bool rawCaptureActive() {
    return active && sensor.runtime().operation_state() ==
        espectre::RuntimeOperationState::RAW_COLLECTION;
  }
#endif
  Reading read() {
    Reading s;
#ifndef BASELINE
    if (!active)
      return s;
    auto &rt = sensor.runtime();
    auto &snapshot = rt.snapshot();
    const auto &cfg = rt.effective_config();
    s.high =
        cfg.detection_algorithm == espectre::DetectionAlgorithm::HIGH_ACCURACY;
    s.hits = cfg.motion_on_hits;
    s.ready = sensor.ready();
    s.motion = s.ready && sensor.motion();
    s.calibrating = snapshot.calibrating;
    s.packets = snapshot.calibration_packets;
    s.target = snapshot.calibration_target_packets;
    s.score = s.ready ? sensor.movement() : 0;
    s.threshold = sensor.threshold();
    if (auto d = rt.diagnostics_sample()) {
      s.generated = d->generator_pps;
      s.received = d->csi_callback_pps;
      s.accepted = d->csi_accepted_pps;
      s.admitted = d->csi_admitted_pps;
      s.fill = d->csi_occupancy_ratio;
#if defined(CSI_WEB_TELEMETRY) && CSI_WEB_TELEMETRY
      s.dropPps = d->csi_pending_frame_drop_pps;
      s.filteredPps = d->csi_filtered_pps;
      s.hwErrorPps = d->csi_hw_error_pps;
      s.missingPps = d->csi_missing_slots_pps;
      s.stalePps = d->csi_stale_pps;
#endif
    }
    const auto &diagnostics = rt.diagnostics();
    const auto &csi = diagnostics.csi;
    s.drops = csi.pending_frame_drops_total;
#if defined(CSI_WEB_TELEMETRY) && CSI_WEB_TELEMETRY
    s.queueDepth = csi.pending_frames;
    s.queueCapacity = csi.pending_frame_capacity;
    s.runtimeLoadPct = diagnostics.performance.runtime_load_percent;
    s.runtimeLoopMaxUs = diagnostics.performance.loop_maximum_us;
#endif
#endif
    return s;
  }
  void startupCalibrationFinished() {
#ifndef BASELINE
    if (!active) return;
    if (restoreManualThresholdAfterBootCalibration) {
      sensor.runtime().set_threshold(manualThreshold);
      restoreManualThresholdAfterBootCalibration = false;
    }
#endif
  }
  bool control(char key) {
#ifndef BASELINE
    if (!active)
      return false;
    auto &rt = sensor.runtime();
    Reading s = read();
    switch (key) {
    case 'c':
      return rt.trigger_recalibration();
    case 'a':
      return rt.set_detection_algorithm(
          s.high ? espectre::DetectionAlgorithm::LIGHTWEIGHT
                 : espectre::DetectionAlgorithm::HIGH_ACCURACY);
    case '+':
    case '-':
      if (!s.ready) return false;
      if (!rt.set_threshold(s.threshold * (key == '+' ? 1.1f : 1.f / 1.1f)))
        return false;
      manualThreshold = sensor.threshold();
      settings.putFloat("manualTrip", manualThreshold);
      return true;
    case '<':
    case '>': {
      int next = s.hits + (key == '>' ? 1 : -1);
      if (next < 1 || next > 20 ||
          !rt.set_motion_hits(next, rt.effective_config().motion_off_hits))
        return false;
      if (settings.putUChar("motionHits", next) != 1) {
        rt.set_motion_hits(s.hits, rt.effective_config().motion_off_hits);
        return false;
      }
      return true;
    }
    }
#endif
    return false;
  }
};
