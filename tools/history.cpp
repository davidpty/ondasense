#define CSI_UTC_OFFSET_SECONDS (-5 * 3600)
#include "HistoryQuery.h"
#include <atomic>
#include <signal.h>
#include <sys/socket.h>
#include "HistoryCsv.h"
#include <cassert>
#include <vector>
#include <string>
#include <algorithm>

// Exercise the real nonblocking transfer state machine with a socket pair.
struct WiFiClient {
  int socket = -1;
  int fd() const { return socket; }
  bool connected() const { return socket >= 0; }
  void stop() {
    close(socket);
    socket = -1;
  }
};
static uint32_t millis() { return 1; }
namespace history {
// Use the local socket's write path for sandboxes that forbid send().
static ssize_t send(int fd, char *data, size_t size, int flags) {
  assert(flags == MSG_DONTWAIT);
  return write(fd, data, std::min<size_t>(size, 128));
}
static std::atomic<uint32_t> clockMinute{0};
static std::atomic<bool> resetRequested{false};
static Statistics statistics() {
  Statistics stats;
  stats.status = Status::Ready;
  return stats;
}
} // namespace history
#include "HistoryTransfer.h"
using namespace history;
static std::vector<Completed> completed;
static void save(const Completed &item) { completed.push_back(item); }
static HistoryRecord get(unsigned index) {
  HistoryRecord r{};
  assert(decode(completed.at(index).bytes, r));
  return r;
}

static void formatTest() {
  uint8_t blank[512];
  memset(blank, 0xff, sizeof blank);
  assert(erasedBlock(blank, sizeof blank));
  blank[511] = 0xfe;
  assert(!erasedBlock(blank, sizeof blank));
  blank[511] = 0xff;
  blank[0] = 0;
  assert(!erasedBlock(blank, sizeof blank));
  assert(crc(reinterpret_cast<const uint8_t *>("123456789"), 9) == 0x29b1);
  HistoryRecord record{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, -64, 14, 15, 16, 17, 18, 0};
  Bytes bytes;
  encode(record, bytes);
  const uint8_t golden[] = {1,  2,  3,   4,  5,  6,  7,  8,  9,    10,
                            11, 12, 192, 14, 15, 16, 17, 18, 0xbd, 0xee};
  assert(!memcmp(golden, bytes, sizeof golden));
  assert(decode(bytes, record) && record.averageRssi == -64);
  for (auto &byte : bytes) {
    byte ^= 1;
    assert(!decode(bytes, record));
    byte ^= 1;
  }
  uint8_t data[headerSize];
  header(1234, data);
  assert(validHeader(1234, data) && !validHeader(1235, data));
  data[4]++;
  assert(!validHeader(1234, data));
  uint8_t flags = 0;
  for (int i = 0; i < 8; ++i) {
    for (int j = 0; j < 255; ++j) {
      float value = feature(i, j);
      assert(quantize(transform(i, value), i == 1 ? -1 : 0, scales[i].upper, flags) == j);
    }
    assert(isnan(feature(i, unavailable)));
  }
  assert(quantize(NAN, 0, 1, flags) == unavailable);
  assert(quantize(INFINITY, 0, 1, flags) == unavailable);
  assert(quantize(2, 0, 1, flags) == 254 && (flags & Saturated));
  assert(isnan(transform(3, -1)));
  Minute minute;
  minute.events = 500;
  assert(minute.finish().motionCount == 254);
  assert(minute.finish().flags & Saturated);
  minute.events = 0;
  minute.score.weight = minute.movingUs = minuteUs + 900000;
  assert(minute.finish().coverage == 100 && minute.finish().motionSeconds == 60);
  assert(minute.finish().flags & Saturated);
}

static void sensingTest() {
  constexpr int64_t utc = 1800000000LL * 1000000;
  constexpr uint32_t interval = 250000;
  Recorder recorder(save);
  recorder.mark(Restart);
  recorder.sync(0, 0);
  recorder.advance(minuteUs);
  assert(completed.empty());
  recorder.sync(0, utc);
  Sample sample{};
  sample.count = 2;
  sample.rssi = -50;
  for (unsigned i = 0; i < 480; ++i) {
    sample.timestamp = i * interval;
    sample.score = i >= 236 && i < 244 ? .8f : .2f;
    sample.motion = i >= 236 && i < 244;
    sample.inputs[0] = sample.motion ? .5f : .01f;
    sample.inputs[1] = -.5f;
    sample.rssi = i % 2 ? -50 : -54;
    assert(recorder.sample(sample, interval) == (i == 236));
    assert(!recorder.sample(sample, interval));
    recorder.advance(sample.timestamp + interval / 2);
  }
  recorder.advance(2 * minuteUs);
  assert(completed.size() == 2);
  auto a = get(0), b = get(1);
  assert(a.flags & Restart);
  assert(a.motionCount == 1 && b.motionCount == 0);
  assert(a.motionSeconds == 1 && b.motionSeconds == 1);
  assert(a.coverage == 100 && b.coverage == 100);
  assert(a.averageRssi == -52 && a.rssiVariation == 4);
  assert(a.environmentalBaseline == 51 && a.peakProbability == 203 && a.averageProbability == 53);
  assert(fabsf(feature(0, a.turbulence) - .5f) < .01f && a.zeroCrossingRate == unavailable);
  assert(a.autocorrelation == 64);
  recorder.mark(Offline);
  recorder.invalidate();
  recorder.advance(3 * minuteUs);
  assert(get(2).coverage == 0 && (get(2).flags & Offline));
  assert(get(2).averageProbability == unavailable && get(2).averageRssi == INT8_MIN);
  sample.motion = true;
  sample.timestamp = 3 * minuteUs;
  assert(!recorder.sample(sample, interval));
  recorder.advance(4 * minuteUs);
  assert(get(3).coverage == 1 && (get(3).quality & Missing));
  assert(get(3).motionCount == 0);
  sample.timestamp = 4 * minuteUs;
  sample.score = NAN;
  assert(!recorder.sample(sample, interval));
  recorder.advance(5 * minuteUs);
  assert(get(4).coverage == 0);
  sample.score = .7f;
  sample.timestamp = 5 * minuteUs;
  recorder.sample(sample, interval);
  sample.timestamp += interval;
  sample.count = 8;
  recorder.sample(sample, interval);
  recorder.advance(6 * minuteUs);
  assert(get(5).quality & Mixed);
  assert(get(5).averageProbability == unavailable && get(5).turbulence == unavailable);
  recorder.sync(6 * minuteUs, utc + 6 * minuteUs);
  assert(recorder.sync(6 * minuteUs, utc + 60 * minuteUs));
  recorder.advance(7 * minuteUs);
  assert(get(6).flags & Clock);
  assert(completed[6].minute == utc / minuteUs + 60);
  assert(recorder.sync(7 * minuteUs, utc + minuteUs));
  recorder.advance(8 * minuteUs);
  assert(get(7).flags & Clock);
  assert(completed[7].minute == utc / minuteUs + 1);
  recorder.advance(8 * minuteUs + 100 * minuteUs);
  assert(completed.size() == 9);
  recorder.reset();
  assert(!recorder.activeMinute());
  recorder.sync(500000000000LL, utc);
  recorder.advance(500000000000LL + minuteUs);
  assert(get(9).coverage == 0);
  recorder.reset();
  recorder.sync(0, utc);
  recorder.mark(Calibration);
  recorder.invalidate();
  recorder.advance(15 * 1000000);
  sample.timestamp = 15 * 1000000;
  sample.motion = false;
  sample.count = 2;
  sample.score = .2f;
  for (int i = 0; i < 120; ++i) {
    recorder.sample(sample, interval);
    sample.timestamp += interval;
  }
  recorder.advance(45 * 1000000);
  recorder.mark(Offline);
  recorder.invalidate();
  recorder.advance(minuteUs);
  assert(get(10).coverage == 50 && get(10).motionCount == 0);
  assert((get(10).flags & (Offline | Calibration)) == (Offline | Calibration));
  assert(get(10).quality & Partial);
}

static void aggregateTest() {
  Aggregate bin;
  assert(isnan(bin.value(Events, 5)));
  HistoryRecord a{};
  a.coverage = 100;
  a.motionSeconds = 40;
  a.averageProbability = 127;
  a.peakProbability = 190;
  bin.add(a);
  assert(bin.value(Events, 5) == 0);
  a.motionCount = 2;
  a.coverage = 50;
  a.motionSeconds = 10;
  a.averageProbability = 254;
  a.peakProbability = 254;
  bin.add(a);
  assert(bin.value(Events, 5) == 2 && bin.value(Duration, 5) == 50);
  assert(bin.value(Peak, 5) == 100 && bin.value(Coverage, 5) == 30);
  assert(fabsf(bin.value(Average, 5) - 66.6667f) < .001f);
  a.flags = High;
  bin.add(a);
  assert(isnan(bin.value(Peak, 5)) && isnan(bin.value(Average, 5)));
  char row[384];
  assert(csvRow(row, sizeof row, completed[0].minute, get(0)));
  assert(strstr(row, "-05:00,1,1,3.2.3,LW,1,1,"));
  auto columns = [](const char *text) { return std::count(text, text + strlen(text), ','); };
  assert(columns(row) == columns(csvHeader));
  assert(csvRow(row, sizeof row, completed[2].minute, get(2)));
  assert(strstr(row, "-05:00,1,1,3.2.3,,,,,"));
  assert(!csvRow(row, 20, completed[0].minute, get(0)));
}

static void queryTest(uint32_t minute) {
  const unsigned slot = minute % dayMinutes;
  assert(slot == 0);
  Query query;
  for (int i = 0; i < 5; ++i) {
    query.start(minute + 1, i, Events);
    unsigned slices = 0;
    while (!query.step())
      assert(++slices < 800);
    assert(query.bin == bins[i]);
    assert(query.values[query.bin - 1] == 1);
    assert(isnan(query.values[query.bin - 2]));
  }
  Statistics stats;
  Index index;
  index.start(stats, minute + 1);
  while (stats.indexing)
    index.step(stats);
  assert(stats.count == 31 && stats.newest == minute && stats.oldest == minute - 30 * dayMinutes);
  assert(stats.peak == 7 && stats.today == 1);
  Completed item = completed[0];
  item.minute = minute + 1;
  assert(append(item) == Result::Written);
  index.written(stats, item);
  while (stats.indexing)
    index.step(stats);
  assert(stats.count == 32 && stats.oldest == minute - 30 * dayMinutes);
  assert(stats.today == 2 && stats.peak == 8);
  clockMinute = minute + 2;
  for (bool csv : {false, true}) {
    int sockets[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == 0);
    WiFiClient client{sockets[0]};
    assert(startTransfer(client, 0, Events, minute, minute + 2, csv));
    assert(client.fd() == -1);
    while (transferStep()) {
    }
    char data[4096]{};
    assert(read(sockets[1], data, sizeof data - 1) > 0);
    if (csv) {
      assert(strstr(data, csvHeader) && strstr(data, "0\r\n\r\n"));
      assert(strstr(data, "-05:00,1,1,3.2.3,LW,1,1,"));
    } else
      assert(strstr(data, "\"history\":[") && strstr(data, "]}"));
    close(sockets[1]);
  }
  int sockets[2];
  assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == 0);
  WiFiClient client{sockets[0]};
  assert(startTransfer(client, 0, Events, minute, minute + 2, true));
  assert(transferStep());
  close(sockets[1]);
  assert(!transferStep() && !transfer.active);
}

static void alignedWindowTest() {
  const int32_t offset = CSI_UTC_OFFSET_SECONDS / 60;
  const uint32_t localMinute = 20000000;
  const uint32_t now = localMinute - offset;
  const uint32_t alignments[] = {5, 5, 15, 60, dayMinutes, dayMinutes};
  const uint16_t binMinutes[] = {1, 5, 15, 60, 360, dayMinutes};
  const uint16_t binCounts[] = {15, 12, 24, 24, 28, 31};
  for (uint8_t range = 0; range < 6; ++range) {
    const uint32_t actual = Query::alignedEnd(now, range);
    Query query;
    query.startAligned(now, range, Events);
    assert(query.end == actual && query.binMinutes == binMinutes[range] &&
           query.binCount == binCounts[range]);
    const uint32_t expected = ((localMinute + alignments[range] - 1) /
                               alignments[range]) * alignments[range];
    assert(int64_t(actual) + offset == expected);
    assert(actual >= now && actual - now < alignments[range]);
  }
  AxisMark marks[32];
  assert(axisMarks(0, now, marks) == 16);
  unsigned labels = 0;
  for (unsigned i = 0; i < 16; ++i) {
    assert(marks[i].offsetMinutes == i);
    if (marks[i].label[0]) ++labels;
  }
  assert(labels == 4);
  assert(axisLabelVisible(4, 28, 0));
  assert(!axisLabelVisible(4, 27, 0));
  assert(Query::alignedEnd(now + 9, 0) == now + 10);

  RecentWindow recent;
  recent.reset(900);
  recent.record(900, true);
  recent.record(914, false);
  recent.record(915, false);
  Query minutes;
  minutes.end = 20;
  minutes.binCount = 15;
  for (unsigned i = 0; i < minutes.binCount; ++i) minutes.values[i] = i;
  minutes.values[3] = NAN;
  auto snapshot = recent.snapshot(1190);
  Plot mixed = makeRecentPlot(minutes, snapshot);
  assert(mixed.end == 1200 && mixed.durationSeconds == 900 && mixed.binCount == 30);
  assert(mixed.bars[0].offsetSeconds == 0 && mixed.bars[0].durationSeconds == 60 &&
         mixed.bars[0].value == 0);
  assert(mixed.bars[3].durationSeconds == 60 && mixed.bars[3].value == noData);
  assert(mixed.bars[10].offsetSeconds == 600 && mixed.bars[10].durationSeconds == 15 &&
         mixed.bars[10].value == 1);
  assert(mixed.bars[11].durationSeconds == 15 && mixed.bars[11].value == 0);
  uint32_t totalSpan = 0;
  for (const auto &bar : mixed.bars) totalSpan += bar.durationSeconds;
  assert(totalSpan == recentWindowSeconds);
  recent.record(1800, true);
  snapshot = recent.snapshot(1810);
  const auto &wrapped = snapshot.buckets[(900 / recentBinSeconds) %
                                          (recentWindowSeconds / recentBinSeconds)];
  assert(wrapped.start == 1800 && wrapped.events == 1 && wrapped.observed);
  recent.reset(2100);
  recent.advance(2130);
  snapshot = recent.snapshot(2140);
  const auto &unobserved = snapshot.buckets[(2130 / recentBinSeconds) %
                                             (recentWindowSeconds / recentBinSeconds)];
  assert(unobserved.start == 2130 && !unobserved.observed && !unobserved.events);
}

static void fileTest() {
  uint32_t day;
  assert(parseDate("20240229", day));
  assert(!parseDate("20260229", day));
  assert(!parseDate("20260132", day));
  assert(parseDate("20261231", day));
  assert(mkdir(HISTORY_ROOT, 0700) == 0);
  const uint32_t first = day * dayMinutes;
  Completed item = completed[0];
  item.minute = first + 17;
  assert(append(item) == Result::Written);
  Reader reader;
  HistoryRecord record;
  assert(reader.get(first, record) == Slot::Absent);
  assert(reader.get(first + 17, record) == Slot::Valid);
  reader.clear();
  assert(append(item) == Result::Conflict);
  char path[pathSize];
  dayPath(day, path, sizeof path);
  int fd = open(path, O_WRONLY | O_APPEND);
  assert(write(fd, item.bytes, 9) == 9);
  close(fd);
  ++item.minute;
  assert(append(item) == Result::Written);
  assert(reader.get(item.minute, record) == Slot::Valid);
  reader.clear();
  fd = open(path, O_RDWR);
  assert(lseek(fd, headerSize + 17 * recordSize, SEEK_SET) >= 0);
  assert(write(fd, "x", 1) == 1);
  close(fd);
  assert(reader.get(first + 17, record) == Slot::Corrupt);
  assert(reader.get(first + 18, record) == Slot::Valid);
  reader.clear();
  item.minute = first + dayMinutes;
  assert(append(item) == Result::Written);
  assert(reader.get(item.minute, record) == Slot::Valid);
  reader.clear();
  for (unsigned d = 2; d < 35; ++d) {
    item.minute = first + d * dayMinutes;
    assert(removeDays(firstMinute(item.minute + 1, 31)));
    assert(append(item) == Result::Written);
  }
  assert(reader.get(first + 2 * dayMinutes, record) == Slot::Absent);
  assert(reader.get(first + 3 * dayMinutes, record) == Slot::Valid);
  assert(reader.get(item.minute, record) == Slot::Valid);
  reader.clear();
  queryTest(item.minute);
  char other[] = HISTORY_ROOT "/settings.bin";
  fd = open(other, O_WRONLY | O_CREAT, 0600);
  assert(fd >= 0);
  close(fd);
  assert(removeDays(0, true));
  assert(access(other, F_OK) == 0);
  assert(reader.get(item.minute, record) == Slot::Absent);
  assert(unlink(other) == 0);
  assert(rmdir(HISTORY_ROOT) == 0);
  assert(append(item) == Result::Error);
}

int main() {
  signal(SIGPIPE, SIG_IGN);
  alignedWindowTest();
  formatTest();
  sensingTest();
  aggregateTest();
  fileTest();
  puts("History format, sensing, aggregation, CSV and storage passed");
}
