#pragma once
#define CSI_SSID "your-2.4GHz-network"
#define CSI_PASSWORD "your-password"
#define CSI_UTC_OFFSET_SECONDS (-5 * 60 * 60)
#define CSI_HOSTNAME "ondasense"
#define CSI_SCREEN_SAVER_SECONDS 60
#define CSI_DISPLAY_ENABLED 1 // Set to 0 for displayless ESP32; build with env:cyd for web/ntfy.
#define CSI_WEB_TELEMETRY 1
// Compile only one detector: 1 = High Accuracy, 0 = Lightweight.
#define CSI_HIGH_ACCURACY_MODE 1

// ntfy push notifications. Keep credentials in this local, ignored config.h.
// CSI_NTFY_SERVER is a hostname; publishing always uses HTTPS on port 443.
#define CSI_NTFY_ENABLED 0
#define CSI_NTFY_SERVER "ntfy.sh"
// ntfy priority 1 (min) through 5 (max)
#define CSI_NTFY_PRIORITY 4

#define CSI_NTFY_TOPIC "replace-with-a-private-topic"
#define CSI_NTFY_TAGS "satellite"
#define CSI_NTFY_TITLE "OndaSense"
#define CSI_NTFY_MESSAGE "Movement detected."
#define CSI_NTFY_TEST_MESSAGE "Test notification."

// Optional ntfy bearer token. Leave empty for a public topic.
#define CSI_NTFY_TOKEN ""

// Optional PEM root CA override. Empty uses ISRG Root X2.
#define CSI_NTFY_CA_CERT ""

// Alert filtering and rate limits.
#define CSI_NTFY_ARM_DELAY_SECONDS 60
#define CSI_NTFY_COOLDOWN_SECONDS 900
#define CSI_NTFY_REMINDER_SECONDS 1800
#define CSI_NTFY_INACTIVITY_RESET_SECONDS 300
#define CSI_NTFY_DAILY_LIMIT 200
#define CSI_NTFY_MAX_QUIET_WAIT_SECONDS 30

// UTC minute history on LittleFS. Retention must be between 1 and 31 days.
#define HISTORY_RETENTION_DAYS 31
#define HISTORY_EXPORT_ENABLED true
