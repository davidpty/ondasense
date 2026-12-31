#pragma once

#include <ESPectre.h>
#include <cstring>

namespace raw_capture {
constexpr unsigned queueDepth = 32;
constexpr unsigned maxPayload = 128;

struct Packet {
  uint64_t capturedAtUs = 0;
  uint32_t wifiRxTimestampUs = 0;
  uint8_t flags = 0, channel = 0, phy = 0, ltf = 0, width = 0;
  int8_t rssi = 0, noiseFloor = 0;
  uint16_t length = 0;
  uint64_t sequence = 0;
  int8_t csi[maxPayload]{};
};

static Packet packets[queueDepth];
static unsigned head = 0, tail = 0, count = 0;
static uint64_t sequence = 0, dropped = 0, sendBackpressure = 0;
static uint8_t sessionId[16]{};
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

inline bool enqueue(void *, const espectre::RawCsiPacketView &view) {
  if (!view.csi || !view.csi_len || view.csi_len > maxPayload)
    return false;
  portENTER_CRITICAL(&mux);
  const uint64_t offered = ++sequence;
  if (count == queueDepth) {
    ++dropped;
    portEXIT_CRITICAL(&mux);
    return false;
  }
  Packet &packet = packets[head];
  packet.capturedAtUs = view.captured_at_us;
  packet.wifiRxTimestampUs = view.wifi_rx_ts_us;
  packet.flags = view.record_flags;
  packet.channel = view.channel;
  packet.rssi = view.rssi_dbm;
  packet.noiseFloor = view.noise_floor_dbm;
  packet.phy = static_cast<uint8_t>(view.phy_mode);
  packet.ltf = static_cast<uint8_t>(view.ltf_type);
  packet.width = static_cast<uint8_t>(view.channel_width);
  packet.length = view.csi_len;
  packet.sequence = offered;
  memcpy(packet.csi, view.csi, view.csi_len);
  head = (head + 1) % queueDepth;
  ++count;
  portEXIT_CRITICAL(&mux);
  return true;
}

inline void beginSession() {
  portENTER_CRITICAL(&mux);
  head = tail = count = 0;
  sequence = dropped = sendBackpressure = 0;
  portEXIT_CRITICAL(&mux);
  for (unsigned i = 0; i < sizeof sessionId; i += 4) {
    const uint32_t random = esp_random();
    memcpy(sessionId + i, &random, sizeof random);
  }
}

inline bool pop(Packet &packet) {
  portENTER_CRITICAL(&mux);
  if (!count) {
    portEXIT_CRITICAL(&mux);
    return false;
  }
  packet = packets[tail];
  tail = (tail + 1) % queueDepth;
  --count;
  portEXIT_CRITICAL(&mux);
  return true;
}

inline uint64_t droppedCount() {
  portENTER_CRITICAL(&mux);
  const uint64_t value = dropped;
  portEXIT_CRITICAL(&mux);
  return value;
}

inline void noteTransportDrop(unsigned amount) {
  portENTER_CRITICAL(&mux);
  dropped += amount;
  sendBackpressure += amount;
  portEXIT_CRITICAL(&mux);
}

inline uint64_t sendBackpressureCount() {
  portENTER_CRITICAL(&mux);
  const uint64_t value = sendBackpressure;
  portEXIT_CRITICAL(&mux);
  return value;
}

inline unsigned queuedCount() {
  portENTER_CRITICAL(&mux);
  const unsigned value = count;
  portEXIT_CRITICAL(&mux);
  return value;
}
} // namespace raw_capture
