#pragma once
#include "HistoryQuery.h"
#include "HistoryCsv.h"

namespace history {
struct Transfer {
  WiFiClient client;
  std::atomic<bool> active{false};
  Query query;
#ifdef CYD
  RecentSnapshot recent;
#endif
  Reader reader;
  uint32_t cursor = 0, end = 0, lastProgress = 0;
  size_t offset = 0, length = 0;
  bool csv = false, final = false, started = false;
  char buffer[2048];
};
static Transfer transfer;

inline void cancelTransfer() {
  auto &t = transfer;
  if (!t.active)
    return;
  t.query.reader.clear();
  t.reader.clear();
  t.client.stop();
  t.active = false;
}

inline bool startTransfer(WiFiClient &client, uint8_t view, Metric metric, uint32_t from,
                          uint32_t to, bool csv) {
  auto &t = transfer;
  const uint32_t now = clockMinute.load();
  const Status status = statistics().status;
  if (t.active || !now || resetRequested || (status != Status::Ready && status != Status::Failed))
    return false;
  t.client = client;
  client = WiFiClient();
  t.csv = csv;
  const uint32_t cutoff = firstMinute(now, retention);
  t.cursor = from > cutoff ? from : cutoff;
  t.end = to < now ? to : now;
  t.started = t.final = false;
  t.offset = t.length = 0;
  t.lastProgress = millis();
  if (!csv) {
#ifdef CYD
    if (view == 0 && metric == Events) {
      t.query.startWindow(now, view, metric, 1, 15);
      t.recent = recentSnapshot();
    } else {
      t.query.startAligned(now, view, metric);
    }
#else
    t.query.startAligned(now, view, metric);
#endif
  }
  t.active = true;
  return true;
}

inline bool transferStep() {
  auto &t = transfer;
  if (!t.active)
    return false;
  if (millis() - t.lastProgress > 5000 || !t.client.connected()) {
    cancelTransfer();
    return false;
  }
  if (t.offset == t.length) {
    if (t.final) {
      cancelTransfer();
      return false;
    }
    t.offset = t.length = 0;
    if (!t.csv) {
      if (!t.query.step()) {
        t.lastProgress = millis();
        return true;
      }
      const auto &q = t.query;
#ifdef CYD
      Plot recentPlot;
      const bool detailed = q.view == 0 && q.metric == Events;
      if (detailed) recentPlot = makeRecentPlot(q, t.recent);
      if (detailed) {
        t.length = snprintf(t.buffer, sizeof t.buffer,
                            "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nCache-Control: "
                            "no-store\r\nConnection: close\r\n\r\n"
                            "{\"end\":%lu,\"duration\":%lu,\"bars\":[",
                            (unsigned long)recentPlot.end,
                            (unsigned long)recentPlot.durationSeconds);
        for (unsigned i = 0; i < recentPlot.binCount; ++i) {
          const auto &bar = recentPlot.bars[i];
          const size_t remaining = sizeof t.buffer - t.length;
          int written = snprintf(t.buffer + t.length, remaining,
                                 bar.value == noData ? "%s[%lu,%lu,null]" : "%s[%lu,%lu,%u]",
                                 i ? "," : "", (unsigned long)bar.offsetSeconds,
                                 (unsigned long)bar.durationSeconds, unsigned(bar.value));
          if (written < 0 || size_t(written) + 2 > remaining) {
            cancelTransfer();
            return false;
          }
          t.length += written;
        }
      } else
#endif
      {
        t.length = snprintf(t.buffer, sizeof t.buffer,
                            "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nCache-Control: "
                            "no-store\r\nConnection: close\r\n\r\n"
                            "{\"end\":%lu,\"step\":%u,\"history\":[",
                            (unsigned long)q.end * 60, q.binMinutes * 60);
        for (unsigned i = 0; i < q.binCount; ++i) {
          const float value = q.values[i];
          const size_t remaining = sizeof t.buffer - t.length;
          int written = snprintf(t.buffer + t.length, remaining,
                                 isfinite(value) ? "%s%.2f" : "%snull", i ? "," : "",
                                 double(value));
          if (written < 0 || size_t(written) + 2 > remaining) {
            cancelTransfer();
            return false;
          }
          t.length += written;
        }
      }
      size_t remaining = sizeof t.buffer - t.length;
      int written = snprintf(t.buffer + t.length, remaining, "],\"axis\":[");
      if (written < 0 || size_t(written) >= remaining) {
        cancelTransfer();
        return false;
      }
      t.length += written;
      AxisMark marks[32];
#ifdef CYD
      const uint32_t axisEnd = detailed ? recentPlot.end / 60 : q.end;
#else
      const uint32_t axisEnd = q.end;
#endif
      const unsigned markCount = axisMarks(q.view, axisEnd, marks);
      for (unsigned i = 0; i < markCount; ++i) {
        remaining = sizeof t.buffer - t.length;
        written = snprintf(t.buffer + t.length, remaining, "%s[%u,\"%s\"]", i ? "," : "",
                           marks[i].offsetMinutes, marks[i].label);
        if (written < 0 || size_t(written) >= remaining) {
          cancelTransfer();
          return false;
        }
        t.length += written;
      }
      memcpy(t.buffer + t.length, "]}", 2);
      t.length += 2;
      t.final = true;
    } else if (!t.started) {
      t.length = snprintf(
          t.buffer, sizeof t.buffer,
          "HTTP/1.1 200 OK\r\nContent-Type: text/csv; charset=utf-8\r\n"
          "Content-Disposition: attachment; filename=ondasense.csv\r\n"
          "Transfer-Encoding: chunked\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n"
          "%x\r\n%s\r\n",
          unsigned(sizeof csvHeader - 1), csvHeader);
      t.started = true;
    } else if (t.cursor >= t.end) {
      memcpy(t.buffer, "0\r\n\r\n", 5);
      t.length = 5;
      t.final = true;
    } else {
      // Leave room for the chunk prefix and suffix. Send only complete rows.
      constexpr size_t prefix = 6;
      size_t size = 0;
      for (unsigned i = 0; i < 64 && t.cursor < t.end && size < sizeof t.buffer - 384; ++i) {
        HistoryRecord r;
        Slot slot = t.reader.get(t.cursor, r);
        if (slot == Slot::Error) {
          cancelTransfer();
          return false;
        }
        if (slot == Slot::Valid) {
          size_t n =
              csvRow(t.buffer + prefix + size, sizeof t.buffer - prefix - size - 2, t.cursor, r);
          if (!n) {
            cancelTransfer();
            return false;
          }
          size += n;
        }
        ++t.cursor;
      }
      if (!size) {
        t.lastProgress = millis();
        return true;
      }
      snprintf(t.buffer, prefix, "%04x", unsigned(uint16_t(size)));
      memcpy(t.buffer + 4, "\r\n", 2);
      memcpy(t.buffer + prefix + size, "\r\n", 2);
      t.length = prefix + size + 2;
    }
  }
  int sent = send(t.client.fd(), t.buffer + t.offset, t.length - t.offset, MSG_DONTWAIT);
  if (sent > 0) {
    t.offset += sent;
    t.lastProgress = millis();
  } else if (!sent || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
    cancelTransfer();
    return false;
  }
  return true;
}
} // namespace history
