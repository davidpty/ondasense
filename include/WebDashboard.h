#pragma once
#include <WiFi.h>
#include <ESPmDNS.h>
#include <time.h>
#ifndef CSI_HIGH_ACCURACY_MODE
#define CSI_HIGH_ACCURACY_MODE 1
#endif
#include "MotionPage.h"

WiFiServer *motionWeb = nullptr;
bool webActive = false;
bool mdnsActive = false;
WiFiClient webClient;
char webRequest[128]{};
char resetToken[33]{}, resetRequest[128]{};
uint32_t tokenIssued = 0;
bool resetHeaders = false;
char resetHost[80]{}, resetOrigin[80]{};
unsigned headerBytes = 0;
size_t webRequestLength = 0;
uint32_t webRequestLastByte = 0;
bool restartAfterWebReply = false;
constexpr unsigned rawBatchRecords = 8;
static uint64_t rawCaptureSentRecords = 0;
static uint8_t rawCaptureReplyBuffer[
    rawBatchRecords * (sizeof(espectre::RawCsiHttpFramePrefix) +
                       sizeof(espectre::RawCsiRecordHeaderV8) + raw_capture::maxPayload)];

void setupMotionWeb() {
  motionWeb = new WiFiServer(80);
  if (!motionWeb) {
    Serial.println("# web server allocation failed");
  }
}

String historyStatusJson() {
  const auto s = history::statistics();
  const char *names[] = {"starting", "ready", "mount failed", "capacity", "error", "resetting"};
  char buffer[640];
  snprintf(buffer, sizeof buffer,
    "{\"status\":\"%s\",\"total\":%u,\"used\":%u,\"available\":%u,"
    "\"mount_error\":%d,\"format_attempted\":%s,\"format_error\":%d,\"clock_ready\":%s,"
    "\"version\":%u,\"quantization\":%u,\"oldest\":%u,\"newest\":%u,"
    "\"interval_s\":60,\"retention_days\":%u,\"records\":%u,\"coverage\":%u,"
    "\"last_write\":%u,\"failures\":%u,\"corrupt\":%u,\"write_us\":%u,"
    "\"max_write_us\":%u,\"dropped_samples\":%u,\"indexing\":%s,\"export\":%s}",
    names[unsigned(s.status)], unsigned(s.total), unsigned(s.used),
    unsigned(s.total >= s.used ? s.total-s.used : 0), int(s.mountError),
    s.formatAttempted ? "true" : "false", int(s.formatError),
    history::clockMinute.load() ? "true" : "false", history::formatVersion,
    history::quantizationVersion, unsigned(s.oldest*60), unsigned(s.newest*60),
    unsigned(history::retention), unsigned(s.count), history::recorder.coverage(),
    unsigned(s.lastWrite), unsigned(s.failures), unsigned(s.corrupt), unsigned(s.writeUs),
    unsigned(s.maxWriteUs), unsigned(history::droppedSamples.load()),
    s.indexing ? "true" : "false", HISTORY_EXPORT_ENABLED ? "true" : "false");
  return buffer;
}

String motionStatusJson() {
  time_t epoch = time(nullptr);
  bool timeValid = epoch >= 1700000000;
  String json;
  json.reserve(1900);
  json += "{\"s\":\"";
  if (reading.calibrating && reading.target) {
    json += "CALIBRATING ";
    json += String(min<uint32_t>(100u, reading.packets * 100u / reading.target));
    json += '%';
  } else {
    json += state();
  }
  json += "\",\"mode\":\"";
  json += String(reading.high ? "HA" : "LW");
  json += "\",\"hits\":";
  json += String(reading.hits);
  json += ",\"t\":";
  json += String(reading.threshold, 6);
  json += ",\"now\":";
  json += String(timeValid ? uint32_t(epoch) : 0);
  json += ",\"offset\":";
  json += String(CSI_UTC_OFFSET_SECONDS);
  json += ",\"ntfy\":\"";
  json += ntfyStatusName();
  json += "\",\"ntfy_enabled\":";
  json += ntfyConfigured() ? "true" : "false";
  json += ",\"ntfy_detail\":\"";
  json += ntfyDetailName();
  json += "\",\"ntfy_http\":";
  json += String(ntfyHttpStatus.load());
  json += ",\"ntfy_tls_error\":";
  json += String(ntfyTlsError.load());
  json += ",\"ntfy_tls_verify\":";
  json += String(ntfyTlsVerifyFlags.load());
  json += ",\"ntfy_tls_issuer\":\"";
  for (size_t i = 0; i < 96; ++i) {
    const char c = ntfyTlsPeerIssuer[i].load();
    if (!c) break;
    if (c == '"' || c == '\\') json += '\\';
    if (static_cast<uint8_t>(c) >= 32) json += c;
  }
  json += "\"";
  json += ",\"ntfy_worker\":";
  json += ntfyWorkerStarted.load() ? "true" : "false";
  json += ",\"ntfy_queue\":";
  json += String(ntfyQueue ? uxQueueMessagesWaiting(ntfyQueue) : 0);
  json += ",\"up_ms\":";
  json += String(millis());
  uint8_t peakHour; uint32_t peak = busiestHourWeek(epoch, peakHour);
  json += ",\"last\":"; json += String(uint32_t(lastMotionEpoch()));
  json += ",\"peak\":"; json += peak ? String(peakHour) : "null";
  json += ",\"today\":"; json += String(timeValid ? history::statistics().today : 0);
  json += ",\"storage\":";
  json += historyStatusJson();
  json += ",\"l\":[";
  for (unsigned i = 0; i < liveTraceSamples; ++i) {
    if (i) json += ',';
    json += String(trace[(pos + i) % liveTraceSamples]);
  }
  json += "]}";
  return json;
}

#if defined(CSI_WEB_TELEMETRY) && CSI_WEB_TELEMETRY
String motionTelemetryJson() {
  String json;
  json.reserve(900);
  json += "{\"ready\":";
  json += reading.ready ? "true" : "false";
  json += ",\"score\":";
  json += String(reading.score, 6);
  json += ",\"generated\":";
  json += String(reading.generated, 1);
  json += ",\"received\":";
  json += String(reading.received, 1);
  json += ",\"accepted\":";
  json += String(reading.accepted, 1);
  json += ",\"admitted\":";
  json += String(reading.admitted, 1);
  json += ",\"fill\":";
  json += String(reading.fill, 3);
  json += ",\"drops\":";
  json += String(reading.drops);
  json += ",\"loop\":";
  json += String(cpu);
  json += ",\"queue_depth\":";
  json += String(reading.queueDepth);
  json += ",\"queue_capacity\":";
  json += String(reading.queueCapacity);
  json += ",\"csi_drop_pps\":";
  json += String(reading.dropPps, 1);
  json += ",\"csi_filtered_pps\":";
  json += String(reading.filteredPps, 1);
  json += ",\"csi_hw_error_pps\":";
  json += String(reading.hwErrorPps, 1);
  json += ",\"csi_missing_pps\":";
  json += String(reading.missingPps, 1);
  json += ",\"csi_stale_pps\":";
  json += String(reading.stalePps, 1);
  json += ",\"runtime_load_pct\":";
  json += String(reading.runtimeLoadPct, 1);
  json += ",\"runtime_loop_max_us\":";
  json += String(reading.runtimeLoopMaxUs);
  json += ",\"loop_gap_max_ms\":";
  json += String(loopGapMaxMs);
  json += ",\"storage\":";
  json += historyStatusJson();
  json += "}";
  return json;
}
#endif

void webReply(WiFiClient &client, const char *type, const String &body) {
  client.print("HTTP/1.1 200 OK\r\nContent-Type: ");
  client.print(type);
  client.print("\r\nCache-Control: no-store\r\nConnection: close\r\nContent-Length: ");
  client.print(body.length());
  client.print("\r\n\r\n");
  client.write(reinterpret_cast<const uint8_t *>(body.c_str()), body.length());
}

void rawCaptureBatchReply(WiFiClient &client) {
  size_t length = 0;
  unsigned records = 0;
  raw_capture::Packet packet;
  const uint64_t dropped = raw_capture::droppedCount();
  const uint64_t backpressure = raw_capture::sendBackpressureCount();
  const uint64_t deviceId = ESP.getEfuseMac();
  for (unsigned i = 0; i < rawBatchRecords && raw_capture::pop(packet); ++i) {
    espectre::RawCsiHttpFramePrefix prefix{};
    prefix.magic = espectre::ESPECTRE_RAW_CSI_RESPONSE_MAGIC;
    prefix.version = espectre::ESPECTRE_RAW_CSI_PROTOCOL_VERSION;
    prefix.record_version = espectre::ESPECTRE_RAW_CSI_RECORD_VERSION;
    prefix.header_len = sizeof prefix;
    memcpy(prefix.session_id, raw_capture::sessionId, sizeof prefix.session_id);
    prefix.stream_sequence = packet.sequence;
    prefix.record_len = sizeof(espectre::RawCsiRecordHeaderV8) + packet.length;
    prefix.fresh_record_total = ++rawCaptureSentRecords;
    prefix.raw_drop_total = dropped;
    prefix.raw_send_backpressure_total = backpressure;

    espectre::RawCsiRecordHeaderV8 record{};
    record.magic = espectre::RAW_CSI_RECORD_MAGIC;
    record.version = espectre::RAW_CSI_RECORD_VERSION_V8;
    record.header_len = sizeof record;
    record.chip = static_cast<uint8_t>(espectre::RawCsiChipType::ESP32);
    record.flags = packet.flags;
    record.seq_num = packet.sequence > UINT32_MAX ? UINT32_MAX : packet.sequence;
    record.num_subcarriers = packet.length / 2;
    record.csi_len_bytes = packet.length;
    record.device_id = deviceId;
    record.device_ticks_us = packet.capturedAtUs;
    record.wifi_rx_ts_us = packet.wifiRxTimestampUs;
    record.channel = packet.channel;
    record.rssi_dbm = packet.rssi;
    record.noise_floor_dbm = packet.noiseFloor;
    record.transport_backpressure_total = dropped;
    record.fresh_record_total = rawCaptureSentRecords;
    record.request_accepted_total = record.seq_num;
    record.phy_mode = packet.phy;
    record.ltf_type = packet.ltf;
    record.channel_width = packet.width;

    memcpy(rawCaptureReplyBuffer + length, &prefix, sizeof prefix);
    length += sizeof prefix;
    memcpy(rawCaptureReplyBuffer + length, &record, sizeof record);
    length += sizeof record;
    memcpy(rawCaptureReplyBuffer + length, packet.csi, packet.length);
    length += packet.length;
    ++records;
  }
  client.printf("HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\n"
                "Cache-Control: no-store\r\nConnection: close\r\n"
                "X-Raw-Active: %u\r\nX-Raw-Dropped: %llu\r\n"
                "X-Raw-Queued: %u\r\nContent-Length: %u\r\n\r\n",
                engine.rawCaptureActive() ? 1 : 0,
                static_cast<unsigned long long>(dropped), raw_capture::queuedCount(),
                static_cast<unsigned>(length));
  if (length && client.write(rawCaptureReplyBuffer, length) != length)
    raw_capture::noteTransportDrop(records);
}

void historyRequest(WiFiClient &client, const char *request) {
  unsigned view, metric;
  int consumed = 0;
  if (sscanf(request, "GET /api/history?v=%u&m=%u %n", &view, &metric, &consumed) == 2 &&
      consumed && view < 6 && metric <= history::Coverage) {
    if (history::startTransfer(client, view, history::Metric(metric), 0, 0, false)) return;
  } else if (HISTORY_EXPORT_ENABLED && !strncmp(request, "GET /api/history.csv", 20)) {
    uint32_t from = 0, to = UINT32_MAX;
    if (request[20] == '?') {
      char start[9], finish[9];
      uint32_t first, last;
      if (sscanf(request+20, "?from=%8[0-9]&to=%8[0-9] %n", start, finish, &consumed) != 2 ||
          !consumed || !history::parseDate(start, first) || !history::parseDate(finish, last) ||
          first > last) {
        client.print("HTTP/1.1 400 Bad Request\r\nConnection: close\r\n\r\nInvalid local dates");
        return;
      }
      const int64_t offsetMinutes = CSI_UTC_OFFSET_SECONDS / 60;
      from = uint32_t(int64_t(first) * history::dayMinutes - offsetMinutes);
      to = uint32_t(int64_t(last + 1) * history::dayMinutes - offsetMinutes);
    } else if (request[20] != ' ') return;
    if (history::startTransfer(client, 0, history::Events, from, to, true)) return;
  } else {
    client.print("HTTP/1.1 400 Bad Request\r\nConnection: close\r\n\r\nInvalid query");
    return;
  }
  client.print("HTTP/1.1 503 Service Unavailable\r\nConnection: close\r\n\r\nHistory busy or unavailable");
}

void handleWebRequest(WiFiClient &client, const char *request) {
  if (!strncmp(request, "POST /api/capture/raw/start ", 28)) {
    if (engine.startRawCapture()) {
      rawCaptureSentRecords = 0;
      client.print("HTTP/1.1 202 Accepted\r\nCache-Control: no-store\r\n"
                   "Connection: close\r\n\r\nRaw CSI capture started; sensing is paused.");
    } else {
      client.print("HTTP/1.1 409 Conflict\r\nConnection: close\r\n\r\n"
                   "Raw CSI capture unavailable or already active.");
    }
  } else if (!strncmp(request, "GET /api/capture/raw/next ", 26)) {
    rawCaptureBatchReply(client);
  } else if (!strncmp(request, "POST /api/capture/raw/stop ", 27)) {
    const bool stopped = engine.stopRawCapture();
    client.printf("HTTP/1.1 %s\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n%s",
                  stopped ? "200 OK" : "409 Conflict",
                  stopped ? "Raw CSI capture stopped; sensing is resuming."
                          : "No raw CSI capture is active.");
  } else
#if defined(CSI_WEB_TELEMETRY) && CSI_WEB_TELEMETRY
  if (!strncmp(request, "GET /api/telemetry ", sizeof("GET /api/telemetry ") - 1)) {
    String json = motionTelemetryJson();
    webReply(client, "application/json; charset=utf-8", json);
  } else
#endif
  if (!strncmp(request, "GET /api/status ", 16)) {
    String json = motionStatusJson();
    webReply(client, "application/json; charset=utf-8", json);
  } else if (!strncmp(request, "GET /api/history-token ", 23)) {
    for (unsigned i = 0; i < 4; ++i)
      snprintf(resetToken+8*i, 9, "%08x", unsigned(esp_random()));
    tokenIssued = millis();
    webReply(client, "text/plain", resetToken);
  } else if (!strncmp(request, "POST /api/history-reset?token=", 30)) {
    const bool valid = resetToken[0] && millis()-tokenIssued < 30000 &&
      !strncmp(request+30, resetToken, 32) && request[62] == ' ' &&
      resetHost[0] && !strncmp(resetOrigin, "http://", 7) &&
      !strcasecmp(resetOrigin+7,resetHost);
    const auto storage = history::statistics();
    if (valid && storage.total && !history::resetRequested &&
        (storage.status == history::Status::Ready || storage.status == history::Status::Failed)) {
      resetToken[0] = 0;
      history::reset();
      historyChanged = true;
      client.print("HTTP/1.1 202 Accepted\r\nConnection: close\r\n\r\nReset queued");
    } else client.print("HTTP/1.1 403 Forbidden\r\nConnection: close\r\n\r\nReset rejected");
  } else if (!strncmp(request, "GET /api/history", 16)) {
    historyRequest(client, request);
  } else if (!strncmp(request, "GET /api/control?cmd=", sizeof("GET /api/control?cmd=") - 1)) {
    String result;
    if (strstr(request, "cmd=up")) {
      command('+');
#if CSI_DISPLAY_ENABLED
      dirty = true;
#endif
      result = message;
    } else if (strstr(request, "cmd=down")) {
      command('-');
#if CSI_DISPLAY_ENABLED
      dirty = true;
#endif
      result = message;
    } else if (strstr(request, "cmd=calibrate")) {
#if !CSI_HIGH_ACCURACY_MODE
      command('c');
#if CSI_DISPLAY_ENABLED
      dirty = true;
#endif
      result = "Calibration started";
#else
      result = "Calibration unavailable in High Accuracy mode";
#endif
    } else if (strstr(request, "cmd=ntfy_test")) {
      result = ntfyQueueJob(true) ? "Test send started" :
          (ntfyConfigured() ? "Test notification unavailable (queue, time, or daily limit)"
                            : "Notifications are disabled or not configured");
    } else if (strstr(request, "cmd=hits_up")) {
      command('>');
#if CSI_DISPLAY_ENABLED
      dirty = true;
#endif
      result = message;
    } else if (strstr(request, "cmd=hits_down")) {
      command('<');
#if CSI_DISPLAY_ENABLED
      dirty = true;
#endif
      result = message;
    } else {
      result = "Unknown command";
    }
    webReply(client, "text/plain; charset=utf-8", result);
  } else if (!strncmp(request, "GET / ", 6)) {
    client.print("HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\nConnection: close\r\nContent-Length: ");
    client.print(sizeof(motionPage) - 1);
    client.print("\r\n\r\n");
    client.write(reinterpret_cast<const uint8_t *>(motionPage), sizeof(motionPage) - 1);
  } else {
    client.print("HTTP/1.1 404 Not Found\r\nConnection: close\r\nContent-Length: 9\r\n\r\nNot found");
  }
  client.stop();
}

void resetWebRequest() {
  webClient.stop();
  webRequestLength = 0;
  webRequestLastByte = 0;
  webRequest[0] = 0;
  resetHeaders = false;
  headerBytes = 0;
  resetHost[0] = resetOrigin[0] = 0;
}

void serviceWebClient(uint32_t now) {
  if (!webClient.connected()) {
    resetWebRequest();
    webClient = motionWeb->accept();
    webRequestLength = 0;
    webRequestLastByte = now;
    webRequest[0] = 0;
    if (!webClient) return;
  }
  int budget = 32;
  while (budget-- > 0 && webClient.available()) {
    int ch = webClient.read();
    if (ch < 0) break;
    webRequestLastByte = now;
    if (ch == '\r') continue;
    if (ch == '\n') {
      webRequest[webRequestLength] = 0;
      if (!resetHeaders && !strncmp(webRequest, "POST /api/history-reset?token=", 30)) {
        strlcpy(resetRequest, webRequest, sizeof resetRequest);
        resetHeaders = true;
        webRequestLength = 0;
        continue;
      }
      if (resetHeaders && webRequestLength) {
        if (!strncasecmp(webRequest,"Host: ",6)) strlcpy(resetHost,webRequest+6,sizeof resetHost);
        if (!strncasecmp(webRequest,"Origin: ",8)) strlcpy(resetOrigin,webRequest+8,sizeof resetOrigin);
        webRequestLength = 0;
        continue;
      }
      handleWebRequest(webClient, resetHeaders ? resetRequest : webRequest);
      resetWebRequest();
      if (restartAfterWebReply) {
        delay(150);
        ESP.restart();
      }
      return;
    }
    if (++headerBytes > 2048) {
      resetWebRequest();
      return;
    }
    if (resetHeaders && webRequestLength + 1 >= sizeof webRequest) continue;
    if (webRequestLength + 1 < sizeof webRequest)
      webRequest[webRequestLength++] = char(ch);
    else {
      resetWebRequest();
      return;
    }
  }
  if (!webClient.connected() ||
      (webRequestLastByte && now - webRequestLastByte > 1000))
    resetWebRequest();
}

void serviceMotionWeb(uint32_t now) {
  if (!motionWeb) return;
  bool connected = WiFi.isConnected();
  if (connected && !webActive) {
    mdnsActive = MDNS.begin(CSI_HOSTNAME);
    if (mdnsActive) MDNS.addService("http", "tcp", 80);
    motionWeb->begin();
    motionWeb->setNoDelay(true);
    webActive = true;
    Serial.printf("# web started mdns=%d ip=%s\n", mdnsActive,
                  WiFi.localIP().toString().c_str());
  } else if (!connected && webActive) {
    motionWeb->stop();
    resetWebRequest();
    if (mdnsActive) MDNS.end();
    mdnsActive = false;
    webActive = false;
  }
  static uint32_t lastPoll = 0;
  if (webActive && now - lastPoll >= 10) {
    lastPoll = now;
    serviceWebClient(now);
  }
}
