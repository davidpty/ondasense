#pragma once
#include <WiFi.h>
#include <ESPmDNS.h>
#include <time.h>
#include "MotionPage.h"

WiFiServer *motionWeb = nullptr;
bool webActive = false;
bool mdnsActive = false;
WiFiClient webClient;
char webRequest[96]{};
size_t webRequestLength = 0;
uint32_t webRequestLastByte = 0;
bool restartAfterWebReply = false;

void setupMotionWeb() {
  motionWeb = new WiFiServer(80);
  if (!motionWeb) {
    Serial.println("# web server allocation failed");
  }
}

String motionStatusJson() {
  time_t epoch = time(nullptr);
  bool timeValid = epoch >= 1700000000;
  String json;
  json.reserve(1400);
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
  json += ",\"last\":"; json += String(uint32_t(lastMotionEpoch));
  json += ",\"peak\":"; json += peak ? String(peakHour) : "null";
  json += ",\"today\":"; json += String(timeValid ? historyTotal(epoch, 24) : 0);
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
  json += ",\"history_save_state\":\"";
  json += historyPersistStateName();
  json += "\",\"history_save_ms\":";
  json += String(historyPersistLastDurationMs);
  json += ",\"history_save_bytes\":";
  json += String(historyPersistLastBytes);
  json += ",\"history_save_failures\":";
  json += String(historyPersistFailureCount);
  json += "}";
  return json;
}
#endif

String motionHistoryJson() {
  time_t epoch = time(nullptr);
  bool timeValid = epoch >= 1700000000;
  uint32_t newest = timeValid ? uint32_t(epoch / 600) : 0;
  String json;
  json.reserve(7000);
  json += "{\"history\":[";
  for (unsigned i = 0; i < historyBucketCount; ++i) {
    if (i) json += ',';
    uint16_t count = timeValid ? historyCountAt(newest - (historyBucketCount - 1 - i)) : 0;
    json += String(count);
  }
  json += "]}";
  return json;
}

void webReply(WiFiClient &client, const char *type, const String &body) {
  client.print("HTTP/1.1 200 OK\r\nContent-Type: ");
  client.print(type);
  client.print("\r\nCache-Control: no-store\r\nConnection: close\r\nContent-Length: ");
  client.print(body.length());
  client.print("\r\n\r\n");
  client.write(reinterpret_cast<const uint8_t *>(body.c_str()), body.length());
}

void handleWebRequest(WiFiClient &client, const char *request) {
#if defined(CSI_WEB_TELEMETRY) && CSI_WEB_TELEMETRY
  if (!strncmp(request, "GET /api/telemetry ", sizeof("GET /api/telemetry ") - 1)) {
    String json = motionTelemetryJson();
    webReply(client, "application/json; charset=utf-8", json);
  } else
#endif
  if (!strncmp(request, "GET /api/status ", 16)) {
    String json = motionStatusJson();
    webReply(client, "application/json; charset=utf-8", json);
  } else if (!strncmp(request, "GET /api/history ", 17)) {
    String json = motionHistoryJson();
    webReply(client, "application/json; charset=utf-8", json);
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
      command('c');
#if CSI_DISPLAY_ENABLED
      dirty = true;
#endif
      result = "Calibration started";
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
    } else if (strstr(request, "cmd=ha") || strstr(request, "cmd=lw")) {
      bool high = strstr(request, "cmd=ha") != nullptr;
      if (high == reading.high) result = "Mode already active";
      else if (engine.saveDetectorMode(high)) {
        result = "Mode saved; rebooting";
        restartAfterWebReply = true;
      } else result = "Could not save mode";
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
}

void serviceWebClient(uint32_t now) {
  if (!webClient.connected()) {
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
    if (ch == '\n') {
      webRequest[webRequestLength] = 0;
      handleWebRequest(webClient, webRequest);
      webRequestLength = 0;
      webRequestLastByte = 0;
      webRequest[0] = 0;
      if (restartAfterWebReply) {
        delay(150);
        ESP.restart();
      }
      return;
    }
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
