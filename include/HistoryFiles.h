#pragma once
#include "History.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>

namespace history {
#ifndef HISTORY_ROOT
#define HISTORY_ROOT "/littlefs/history"
#endif
inline bool erasedBlock(const uint8_t *bytes, size_t length) {
  for (size_t i = 0; i < length; ++i)
    if (bytes[i] != 0xff) return false;
  return true;
}

constexpr size_t pathSize = sizeof(HISTORY_ROOT) + 13;
constexpr uint32_t daySize = headerSize + dayMinutes * recordSize;
constexpr uint32_t firstMinute(uint32_t end, uint32_t days) {
  return end > days * dayMinutes ? end - days * dayMinutes : 0;
}

inline void dayPath(uint32_t day, char *path, size_t size) {
  const time_t epoch = time_t(int64_t(day) * 86400);
  tm date{};
  gmtime_r(&epoch, &date);
  strftime(path, size, HISTORY_ROOT "/%Y%m%d.bin", &date);
}

inline bool parseDate(const char *date, uint32_t &day) {
  unsigned year, month, number;
  for (int i = 0; i < 8; ++i)
    if (date[i] < '0' || date[i] > '9')
      return false;
  if (sscanf(date, "%4u%2u%2u", &year, &month, &number) != 3 || year < 1970 || year > 2099 ||
      month < 1 || month > 12 || number < 1 || number > 31)
    return false;
  // Count days in UTC independently of the configured presentation timezone.
  const unsigned prior = year - 1;
  const unsigned leap = prior / 4 - prior / 100 + prior / 400;
  constexpr uint16_t starts[] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
  day = (year - 1970) * 365 + leap - 477 + starts[month - 1] + number - 1;
  if (month > 2 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0))
    ++day;
  char expected[pathSize];
  dayPath(day, expected, sizeof expected);
  return !strncmp(expected + strlen(HISTORY_ROOT) + 1, date, 8);
}

inline bool readHeader(int fd, uint32_t day) {
  uint8_t data[headerSize];
  return read(fd, data, sizeof data) == sizeof data && validHeader(day, data);
}

enum class Result { Written, Conflict, Error };
inline Result append(const Completed &item) {
  const uint32_t day = item.minute / dayMinutes;
  const off_t position = headerSize + (item.minute % dayMinutes) * recordSize;
  char path[pathSize];
  dayPath(day, path, sizeof path);
  int fd = open(path, O_RDWR | O_CREAT, 0600);
  if (fd < 0)
    return Result::Error;
  Result result = Result::Error;
  do {
    off_t length = lseek(fd, 0, SEEK_END);
    if (length < 0 || length > off_t(daySize))
      break;
    if (length < off_t(headerSize)) {
      if (ftruncate(fd, 0) || lseek(fd, 0, SEEK_SET) != 0)
        break;
      uint8_t data[headerSize];
      header(day, data);
      if (write(fd, data, sizeof data) != sizeof data)
        break;
      length = headerSize;
    } else {
      if (lseek(fd, 0, SEEK_SET) != 0 || !readHeader(fd, day))
        break;
      const off_t aligned = length - (length - headerSize) % recordSize;
      if (aligned != length && ftruncate(fd, aligned))
        break;
      length = aligned;
      if (length > position) {
        result = Result::Conflict;
        break;
      }
      if (lseek(fd, length, SEEK_SET) != length)
        break;
    }
    // Only fill gaps in a day that actually receives a new record.
    // A zero slot has no valid CRC and is distinct from a measured idle minute.
    uint8_t gaps[recordSize * 16]{};
    while (length < position) {
      size_t size = position - length;
      if (size > sizeof gaps)
        size = sizeof gaps;
      if (write(fd, gaps, size) != ssize_t(size))
        break;
      length += size;
    }
    if (length == position && write(fd, item.bytes, recordSize) == recordSize && fsync(fd) == 0)
      result = Result::Written;
  } while (false);
  if (close(fd) != 0)
    return Result::Error;
  return result;
}

enum class Slot { Absent, Valid, Corrupt, Error };
// Read sequentially with one descriptor. Reopen at a day boundary or seek
// when switching between unrelated ranges. No directory-wide buffer.
class Reader {
  int fd = -1;
  uint32_t day = UINT32_MAX, next = 0, end = 0;
  Slot status = Slot::Absent;

public:
  Reader() = default;
  Reader(const Reader &) = delete;
  ~Reader() { clear(); }
  void clear() {
    if (fd >= 0)
      close(fd);
    fd = -1;
    day = UINT32_MAX;
  }
  Slot get(uint32_t minute, HistoryRecord &r) {
    const uint32_t target = minute / dayMinutes;
    if (day != target) {
      clear();
      day = target;
      char path[pathSize];
      dayPath(day, path, sizeof path);
      fd = open(path, O_RDONLY);
      if (fd < 0)
        status = errno == ENOENT ? Slot::Absent : Slot::Error;
      else {
        struct stat info{};
        if (fstat(fd, &info))
          status = Slot::Error;
        else if (info.st_size < off_t(headerSize) || info.st_size > off_t(daySize) ||
                 !readHeader(fd, day))
          status = Slot::Corrupt;
        else {
          status = Slot::Valid;
          next = day * dayMinutes;
          end = next + (info.st_size - headerSize) / recordSize;
        }
      }
    }
    if (status != Slot::Valid)
      return status;
    if (minute >= end)
      return Slot::Absent;
    if (next != minute) {
      const off_t position = headerSize + (minute % dayMinutes) * recordSize;
      if (lseek(fd, position, SEEK_SET) != position)
        return Slot::Error;
    }
    Bytes bytes;
    if (read(fd, bytes, recordSize) != recordSize)
      return Slot::Error;
    next = minute + 1;
    if (decode(bytes, r))
      return Slot::Valid;
    for (auto byte : bytes)
      if (byte)
        return Slot::Corrupt;
    return Slot::Absent;
  }
};

inline bool removeDays(uint32_t cutoff, bool reset = false) {
  DIR *dir = opendir(HISTORY_ROOT);
  if (!dir)
    return false;
  bool ok = true;
  while (auto *entry = readdir(dir)) {
    const char *name = entry->d_name;
    uint32_t day;
    if (strlen(name) != 12 || strcmp(name + 8, ".bin") || !parseDate(name, day))
      continue;
    if (!reset && (day + 1) * dayMinutes > cutoff)
      continue;
    char path[pathSize];
    dayPath(day, path, sizeof path);
    if (unlink(path))
      ok = false;
  }
  closedir(dir);
  return ok;
}
} // namespace history
