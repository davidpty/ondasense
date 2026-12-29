#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <Preferences.h>
#include <time.h>
#include <atomic>

#ifndef CSI_NTFY_ENABLED
#define CSI_NTFY_ENABLED 0
#endif
#ifndef CSI_NTFY_SERVER
#define CSI_NTFY_SERVER "ntfy.sh"
#endif
#ifndef CSI_NTFY_CA_CERT
#define CSI_NTFY_CA_CERT ""
#endif
#ifndef CSI_NTFY_TOPIC
#define CSI_NTFY_TOPIC ""
#endif
#ifndef CSI_NTFY_TOKEN
#define CSI_NTFY_TOKEN ""
#endif
#ifndef CSI_NTFY_TITLE
#define CSI_NTFY_TITLE "Motion"
#endif
#ifndef CSI_NTFY_MESSAGE
#define CSI_NTFY_MESSAGE "Motion detected by the CYD motion detector."
#endif
#ifndef CSI_NTFY_TEST_MESSAGE
#define CSI_NTFY_TEST_MESSAGE "Test notification from the motion detector."
#endif
#ifndef CSI_NTFY_PRIORITY
#define CSI_NTFY_PRIORITY 4
#endif
#ifndef CSI_NTFY_TAGS
#define CSI_NTFY_TAGS ""
#endif
#ifndef CSI_NTFY_ARM_DELAY_SECONDS
#define CSI_NTFY_ARM_DELAY_SECONDS 60
#endif
#ifndef CSI_NTFY_COOLDOWN_SECONDS
#define CSI_NTFY_COOLDOWN_SECONDS 900
#endif
#ifndef CSI_NTFY_REMINDER_SECONDS
#define CSI_NTFY_REMINDER_SECONDS 1800
#endif
#ifndef CSI_NTFY_INACTIVITY_RESET_SECONDS
#define CSI_NTFY_INACTIVITY_RESET_SECONDS 300
#endif
#ifndef CSI_NTFY_DAILY_LIMIT
#define CSI_NTFY_DAILY_LIMIT 30
#endif
#ifndef CSI_NTFY_MAX_QUIET_WAIT_SECONDS
#define CSI_NTFY_MAX_QUIET_WAIT_SECONDS 30
#endif

// Explicit Let's Encrypt trust anchors avoid an ESP-IDF CA-bundle chain
// verification failure seen with some Let's Encrypt chains. For a self-hosted
// ntfy server, set CSI_NTFY_CA_CERT in config.h to its trusted root CA PEM.
static const char ntfyRootX2[] PROGMEM = R"NTFYCA(-----BEGIN CERTIFICATE-----
MIICGzCCAaGgAwIBAgIQQdKd0XLq7qeAwSxs6S+HUjAKBggqhkjOPQQDAzBPMQsw
CQYDVQQGEwJVUzEpMCcGA1UEChMgSW50ZXJuZXQgU2VjdXJpdHkgUmVzZWFyY2gg
R3JvdXAxFTATBgNVBAMTDElTUkcgUm9vdCBYMjAeFw0yMDA5MDQwMDAwMDBaFw00
MDA5MTcxNjAwMDBaME8xCzAJBgNVBAYTAlVTMSkwJwYDVQQKEyBJbnRlcm5ldCBT
ZWN1cml0eSBSZXNlYXJjaCBHcm91cDEVMBMGA1UEAxMMSVNSRyBSb290IFgyMHYw
EAYHKoZIzj0CAQYFK4EEACIDYgAEzZvVn4CDCuwJSvMWSj5cz3es3mcFDR0HttwW
+1qLFNvicWDEukWVEYmO6gbf9yoWHKS5xcUy4APgHoIYOIvXRdgKam7mAHf7AlF9
ItgKbppbd9/w+kHsOdx1ymgHDB/qo0IwQDAOBgNVHQ8BAf8EBAMCAQYwDwYDVR0T
AQH/BAUwAwEB/zAdBgNVHQ4EFgQUfEKWrt5LSDv6kviejM9ti6lyN5UwCgYIKoZI
zj0EAwMDaAAwZQIwe3lORlCEwkSHRhtFcP9Ymd70/aTSVaYgLXTWNLxBo1BfASdW
tL4ndQavEi51mI38AjEAi/V3bNTIZargCyzuFJ0nN6T5U6VR5CmD1/iQMVtCnwr1
/q4AaOeMSQ+2b1tbFfLn
-----END CERTIFICATE-----
)NTFYCA";
#ifndef CSI_UTC_OFFSET_SECONDS
#define CSI_UTC_OFFSET_SECONDS (-5 * 60 * 60)
#endif

enum class NtfyStatus : uint8_t {
  NTFY_DISABLED, CONFIG, ARMING, ARMED, QUEUED, WAIT_QUIET, SENDING, SENT, ERROR, LIMIT
};
enum class NtfyDetail : uint8_t {
  NONE, CONFIG_INVALID, WORKER_START_FAILED, WIFI_OFFLINE, TLS_CONNECT_FAILED,
  TLS_OK, HTTP_ACCEPTED, HTTP_REJECTED, HTTP_RESPONSE_TIMEOUT
};

struct NtfyJob {
  bool test;
  uint32_t day;
  uint8_t dailyCount;
};

QueueHandle_t ntfyQueue = nullptr;
Preferences ntfyPreferences;
bool ntfyPreferencesReady = false;
std::atomic<uint8_t> ntfyStatus{static_cast<uint8_t>(NtfyStatus::NTFY_DISABLED)};
std::atomic<uint8_t> ntfyDetail{static_cast<uint8_t>(NtfyDetail::NONE)};
std::atomic<uint16_t> ntfyHttpStatus{0};
std::atomic<int32_t> ntfyTlsError{0};
std::atomic<uint32_t> ntfyTlsVerifyFlags{0};
std::atomic<bool> ntfyWorkerStarted{false};
std::atomic<bool> ntfyTrafficBusy{false};
std::atomic<uint32_t> ntfyLastDetectorMotion{0};
std::atomic<uint32_t> ntfyTrafficGuardUntil{0};
bool ntfyArmed = false;
bool ntfyEpisode = false;
uint32_t ntfyArmAt = 0, ntfyEpisodeLastMotion = 0, ntfyLastAccepted = 0;
uint32_t ntfyLastReminder = 0;
uint32_t ntfyDailyKey = 0;
uint8_t ntfyDailyCount = 0;
std::atomic<char> ntfyTlsPeerIssuer[96]{};

const char *ntfyStatusName() {
  switch (static_cast<NtfyStatus>(ntfyStatus.load())) {
  case NtfyStatus::NTFY_DISABLED: return "disabled";
  case NtfyStatus::CONFIG: return "configure";
  case NtfyStatus::ARMING: return "arming";
  case NtfyStatus::ARMED: return "armed";
  case NtfyStatus::QUEUED: return "queued";
  case NtfyStatus::WAIT_QUIET: return "waiting quiet";
  case NtfyStatus::SENDING: return "sending";
  case NtfyStatus::SENT: return "sent";
  case NtfyStatus::ERROR: return "error";
  case NtfyStatus::LIMIT: return "daily limit";
  }
  return "unknown";
}

const char *ntfyDetailName() {
  switch (static_cast<NtfyDetail>(ntfyDetail.load())) {
  case NtfyDetail::NONE: return "none";
  case NtfyDetail::CONFIG_INVALID: return "config_invalid";
  case NtfyDetail::WORKER_START_FAILED: return "worker_start_failed";
  case NtfyDetail::WIFI_OFFLINE: return "wifi_offline";
  case NtfyDetail::TLS_CONNECT_FAILED: return "tls_connect_failed";
  case NtfyDetail::TLS_OK: return "tls_verified";
  case NtfyDetail::HTTP_ACCEPTED: return "http_accepted";
  case NtfyDetail::HTTP_REJECTED: return "http_rejected";
  case NtfyDetail::HTTP_RESPONSE_TIMEOUT: return "http_response_timeout";
  }
  return "unknown";
}

bool ntfyTopicValid() {
  const size_t n = strlen(CSI_NTFY_TOPIC);
  if (!n || n > 64) return false;
  for (size_t i = 0; i < n; ++i) {
    const char c = CSI_NTFY_TOPIC[i];
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
          (c >= '0' && c <= '9') || c == '-' || c == '_')) return false;
  }
  return true;
}

bool ntfyConfigured() {
  if (!CSI_NTFY_ENABLED || !ntfyTopicValid() || !*CSI_NTFY_SERVER ||
      strlen(CSI_NTFY_SERVER) > 120 || CSI_NTFY_PRIORITY < 1 ||
      CSI_NTFY_PRIORITY > 5) return false;
  for (const char *p = CSI_NTFY_SERVER; *p; ++p) {
    const char c = *p;
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
          (c >= '0' && c <= '9') || c == '.' || c == '-')) return false;
  }
  return true;
}

void ntfyHeaderValue(char *out, size_t capacity, const char *value) {
  size_t j = 0;
  if (!capacity) return;
  for (size_t i = 0; value && value[i] && j + 1 < capacity; ++i) {
    const unsigned char c = static_cast<unsigned char>(value[i]);
    if (c >= 32 && c != 127) out[j++] = static_cast<char>(c);
  }
  out[j] = 0;
}

enum class NtfyPublishResult : uint8_t { ACCEPTED, CONNECT_FAILED, UNCERTAIN };

// Expose mbedTLS's certificate verification flags for read-only API diagnostics.
class NtfySecureClient : public WiFiClientSecure {
public:
  // Observe verification before Arduino frees the context on failure.
  // Leave all verification flags intact.
  static int observe(void *, mbedtls_x509_crt *crt, int depth, uint32_t *flags) {
    ntfyTlsVerifyFlags.fetch_or(*flags);
    if (depth == 0) {
      char issuer[96]{};
      mbedtls_x509_dn_gets(issuer, sizeof issuer, &crt->issuer);
      for (size_t i = 0; i < sizeof issuer; ++i)
        ntfyTlsPeerIssuer[i].store(issuer[i]);
    }
    return 0;
  }

  bool connectVerified() {
    setPlainStart();
    if (!connect(CSI_NTFY_SERVER, 443, 4000)) {
      ntfyTlsError.store(sslclient->last_error);
      return false;
    }
    mbedtls_ssl_set_verify(&sslclient->ssl_ctx, observe, nullptr);
    int result = ssl_starttls_handshake(sslclient.get());
    ntfyTlsError.store(result < 0 ? result : 0);
    if (result < 0 || mbedtls_ssl_get_verify_result(&sslclient->ssl_ctx) != 0) {
      stop();
      return false;
    }
    _stillinPlainStart = false;
    return true;
  }
};

NtfyPublishResult ntfyPublish(const char *message) {
  ntfyHttpStatus.store(0);
  ntfyTlsError.store(0);
  ntfyTlsVerifyFlags.store(0);
  if (!WiFi.isConnected()) {
    ntfyDetail.store(static_cast<uint8_t>(NtfyDetail::WIFI_OFFLINE));
    return NtfyPublishResult::CONNECT_FAILED;
  }
  NtfySecureClient client;
  client.setTimeout(2500);
  client.setHandshakeTimeout(15);
  if (*CSI_NTFY_CA_CERT) client.setCACert(CSI_NTFY_CA_CERT);
  else client.setCACert(ntfyRootX2);
  ntfyTlsPeerIssuer[0].store(0);
  if (!client.connectVerified()) {
    ntfyDetail.store(static_cast<uint8_t>(NtfyDetail::TLS_CONNECT_FAILED));
    return NtfyPublishResult::CONNECT_FAILED;
  }

  if (!message) {
    ntfyDetail.store(static_cast<uint8_t>(NtfyDetail::TLS_OK));
    return NtfyPublishResult::ACCEPTED;
  }
  char title[96], tags[128], token[192];
  ntfyHeaderValue(title, sizeof title, CSI_NTFY_TITLE);
  ntfyHeaderValue(tags, sizeof tags, CSI_NTFY_TAGS);
  ntfyHeaderValue(token, sizeof token, CSI_NTFY_TOKEN);
  client.printf("POST /%s HTTP/1.1\r\nHost: %s\r\n", CSI_NTFY_TOPIC,
                CSI_NTFY_SERVER);
  client.print("User-Agent: cyd-motion/1\r\nContent-Type: text/plain; charset=utf-8\r\n");
  client.printf("X-Title: %s\r\nX-Priority: %d\r\n", title,
                CSI_NTFY_PRIORITY);
  if (*tags) client.printf("X-Tags: %s\r\n", tags);
  if (*token) client.printf("Authorization: Bearer %s\r\n", token);
  client.printf("Content-Length: %u\r\nConnection: close\r\n\r\n%s",
                static_cast<unsigned>(strlen(message)), message);

  const uint32_t deadline = millis() + 2500;
  char line[48]{};
  size_t length = 0;
  while (int32_t(millis() - deadline) < 0 && client.connected()) {
    while (client.available()) {
      const int ch = client.read();
      if (ch == '\n') {
        line[length] = 0;
        const char *space = strchr(line, ' ');
        const int code = space ? atoi(space + 1) : 0;
        ntfyHttpStatus.store(static_cast<uint16_t>(code));
        client.stop();
        const bool accepted = code >= 200 && code < 300;
        ntfyDetail.store(static_cast<uint8_t>(accepted ? NtfyDetail::HTTP_ACCEPTED
                                                       : NtfyDetail::HTTP_REJECTED));
        return accepted ? NtfyPublishResult::ACCEPTED : NtfyPublishResult::UNCERTAIN;
      }
      if (ch >= 0 && ch != '\r' && length + 1 < sizeof line)
        line[length++] = static_cast<char>(ch);
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
  client.stop();
  ntfyDetail.store(static_cast<uint8_t>(NtfyDetail::HTTP_RESPONSE_TIMEOUT));
  return NtfyPublishResult::UNCERTAIN;
}

void ntfyWorker(void *) {
  // Check HTTPS once during arming without transmitting credentials or a message.
  if (esp_reset_reason() == ESP_RST_POWERON || esp_reset_reason() == ESP_RST_EXT) {
    while (!WiFi.isConnected() || millis() < 15000 || time(nullptr) < 1700000000) vTaskDelay(pdMS_TO_TICKS(100));
    ntfyTrafficBusy.store(true);
    ntfyPublish(nullptr);
    ntfyTrafficGuardUntil.store(millis() + 5000);
    ntfyTrafficBusy.store(false);
  }
  NtfyJob job{};
  for (;;) {
    if (xQueueReceive(ntfyQueue, &job, portMAX_DELAY) != pdTRUE) continue;
    // Publish only after the detector has been quiet, keeping the TLS burst
    // away from motion; the bounded wait prevents a constantly active
    // detector from holding a confirmed alert indefinitely.
    if (!job.test) {
      const uint32_t waitStarted = millis();
      ntfyStatus.store(static_cast<uint8_t>(NtfyStatus::WAIT_QUIET));
      for (;;) {
        const uint32_t last = ntfyLastDetectorMotion.load();
        const uint32_t now = millis();
        if (!last || now - last >= 5000 ||
            now - waitStarted >= CSI_NTFY_MAX_QUIET_WAIT_SECONDS * 1000UL) break;
        vTaskDelay(pdMS_TO_TICKS(250));
      }
    }
    if (ntfyPreferencesReady) {
      ntfyPreferences.putUInt("day", job.day);
      ntfyPreferences.putUChar("count", job.dailyCount);
    }
    ntfyStatus.store(static_cast<uint8_t>(NtfyStatus::SENDING));
    ntfyTrafficBusy.store(true);
    const char *text = job.test ? CSI_NTFY_TEST_MESSAGE : CSI_NTFY_MESSAGE;
    NtfyPublishResult result = NtfyPublishResult::CONNECT_FAILED;
    for (uint8_t attempt = 0; attempt < 3 &&
         result == NtfyPublishResult::CONNECT_FAILED; ++attempt) {
      result = ntfyPublish(text);
      if (result == NtfyPublishResult::CONNECT_FAILED && attempt < 2)
        vTaskDelay(pdMS_TO_TICKS(2000u << attempt));
    }
    ntfyTrafficBusy.store(false);
    ntfyTrafficGuardUntil.store(millis() + 5000);
    ntfyStatus.store(static_cast<uint8_t>(result == NtfyPublishResult::ACCEPTED
                                             ? NtfyStatus::SENT : NtfyStatus::ERROR));
  }
}

void ntfyBegin() {
  if (!CSI_NTFY_ENABLED) {
    ntfyStatus.store(static_cast<uint8_t>(NtfyStatus::NTFY_DISABLED));
    return;
  }
  if (!ntfyConfigured()) {
    ntfyDetail.store(static_cast<uint8_t>(NtfyDetail::CONFIG_INVALID));
    ntfyStatus.store(static_cast<uint8_t>(NtfyStatus::CONFIG));
    return;
  }
  ntfyPreferencesReady = ntfyPreferences.begin("ntfy", false);
  if (ntfyPreferencesReady) {
    ntfyDailyKey = ntfyPreferences.getUInt("day", 0);
    ntfyDailyCount = ntfyPreferences.getUChar("count", 0);
  }
  ntfyQueue = xQueueCreate(1, sizeof(NtfyJob));
  if (!ntfyQueue || xTaskCreatePinnedToCore(ntfyWorker, "ntfy", 16384, nullptr,
                                             tskIDLE_PRIORITY, nullptr, 0) != pdPASS) {
    ntfyDetail.store(static_cast<uint8_t>(NtfyDetail::WORKER_START_FAILED));
    ntfyStatus.store(static_cast<uint8_t>(NtfyStatus::ERROR));
    return;
  }
  ntfyWorkerStarted.store(true);
  ntfyArmAt = 0; // Set only after calibration reports ready.
  ntfyStatus.store(static_cast<uint8_t>(NtfyStatus::ARMING));
}

bool ntfyQueueJob(bool test) {
  if (!ntfyConfigured() || !ntfyQueue || !ntfyWorkerStarted.load()) return false;
  const time_t epoch = time(nullptr);
  if (epoch < 1700000000) return false;
  const uint32_t day = static_cast<uint32_t>((epoch + CSI_UTC_OFFSET_SECONDS) / 86400);
  if (day != ntfyDailyKey) {
    ntfyDailyKey = day;
    ntfyDailyCount = 0;
  }
  if (ntfyDailyCount >= CSI_NTFY_DAILY_LIMIT) {
    ntfyStatus.store(static_cast<uint8_t>(NtfyStatus::LIMIT));
    return false;
  }
  ++ntfyDailyCount;
  NtfyJob job{test, day, ntfyDailyCount};
  if (xQueueSend(ntfyQueue, &job, 0) != pdTRUE) {
    --ntfyDailyCount;
    return false;
  }
  ntfyStatus.store(static_cast<uint8_t>(NtfyStatus::QUEUED));
  return true;
}

void ntfySample(bool ready, bool calibrating, bool motion, uint32_t now) {
  if (!ntfyConfigured() || !ntfyQueue) return;
  if (!ready || calibrating) {
    ntfyArmed = false;
    ntfyArmAt = 0;
    ntfyEpisode = false;
    ntfyStatus.store(static_cast<uint8_t>(NtfyStatus::ARMING));
    return;
  }
  if (!ntfyArmed) {
    if (!ntfyArmAt) ntfyArmAt = now + CSI_NTFY_ARM_DELAY_SECONDS * 1000UL;
    if (int32_t(now - ntfyArmAt) >= 0) {
      ntfyArmed = true;
      ntfyStatus.store(static_cast<uint8_t>(NtfyStatus::ARMED));
    } else {
      ntfyStatus.store(static_cast<uint8_t>(NtfyStatus::ARMING));
      return;
    }
  }
  if (motion) {
    ntfyLastDetectorMotion.store(now ? now : 1);
  }
  if (ntfyEpisode && now - ntfyEpisodeLastMotion >=
                         CSI_NTFY_INACTIVITY_RESET_SECONDS * 1000UL) {
    ntfyEpisode = false;
    ntfyLastReminder = 0;
  }
  const bool counted = motion && !ntfyTrafficBusy.load() &&
      int32_t(now - ntfyTrafficGuardUntil.load()) >= 0;
  if (counted) ntfyEpisodeLastMotion = now;

  const time_t epoch = time(nullptr);
  if (epoch < 1700000000) return;
  const uint32_t day = static_cast<uint32_t>((epoch + CSI_UTC_OFFSET_SECONDS) / 86400);
  if (day != ntfyDailyKey) {
    ntfyDailyKey = day;
    ntfyDailyCount = 0;
  }
  if (counted && !ntfyEpisode) {
    ntfyEpisode = true;
    ntfyEpisodeLastMotion = now;
    if (ntfyDailyCount >= CSI_NTFY_DAILY_LIMIT) {
      ntfyStatus.store(static_cast<uint8_t>(NtfyStatus::LIMIT));
    } else if (!ntfyLastAccepted || now - ntfyLastAccepted >=
                                      CSI_NTFY_COOLDOWN_SECONDS * 1000UL) {
      if (ntfyQueueJob(false)) {
        ntfyLastReminder = now;
        ntfyLastAccepted = now;
      }
    }
  } else if (counted && ntfyEpisode && now - ntfyLastReminder >=
                                    CSI_NTFY_REMINDER_SECONDS * 1000UL &&
             ntfyEpisodeLastMotion &&
             now - ntfyEpisodeLastMotion <
                 CSI_NTFY_INACTIVITY_RESET_SECONDS * 1000UL) {
    if (ntfyQueueJob(false)) {
      ntfyLastReminder = now;
      ntfyLastAccepted = now;
    }
  }
}

