#pragma once
constexpr unsigned graphWidth = 280;
constexpr unsigned graphHeight = 150;
constexpr unsigned graphTop = 62;
constexpr unsigned graphValueMax = graphHeight - 6;
constexpr size_t graphPixelCount = graphWidth * graphHeight;
constexpr size_t graphMaskBytes = (graphPixelCount + 3u) / 4u;
constexpr uint8_t graphGridColor = 0x49;
// Four graph colors fit in two bits, leaving 31 KB available for TLS.
uint8_t nextGraphMask[graphMaskBytes]{};
uint8_t displayedGraphMask[graphMaskBytes]{};
uint8_t historyGraphValues[graphWidth]{};
uint8_t displayView = 0; // NOW, 1H, 6H, 24H, 7D
float graphPeak = 1.f;
uint32_t historyGraphPeak = 1;
uint32_t historyGraphStart = 0;
uint32_t historyGraphEndEpoch = 0;
uint32_t historyGraphSlots = 0;
bool historyGraphTimeValid = false;
bool graphFrameValid = false;
uint8_t graphFullRedrawRow = 0;
uint8_t graphColor(const uint8_t *mask, size_t pixel) {
  const uint8_t state = (mask[pixel >> 2] >> ((pixel & 3u) * 2u)) & 3u;
  return state == 1 ? 0x1f : state == 2 ? 0xff : state == 3 ? graphGridColor : 0;
}
void setGraphColor(size_t pixel, uint8_t color) {
  const unsigned shift = (pixel & 3u) * 2u;
  const unsigned state = color == 0x1f ? 1 : color == 0xff ? 2 : 3;
  auto &bits = nextGraphMask[pixel >> 2];
  bits = (bits & ~(3u << shift)) | (state << shift);
}
void pushGraphSpan(int y, int first, int count) {
  uint8_t colors[graphWidth];
  for (int i = 0; i < count; ++i)
    colors[i] = graphColor(nextGraphMask, y * graphWidth + first + i);
  display.pushImage(30 + first, graphTop + y, count, 1, colors);
}
void rememberGraphFrame() {
  memcpy(displayedGraphMask, nextGraphMask, graphMaskBytes);
}
bool graphDrawPending = false;
bool chart();
void drawAxes();

uint32_t historyValueAtPixel(unsigned x) {
  if (displayView == 4) {
    const uint32_t first = uint64_t(x) * historyGraphSlots / graphWidth +
        (uint64_t(x) * historyGraphSlots % graphWidth != 0);
    const uint32_t end = uint64_t(x + 1) * historyGraphSlots / graphWidth +
        (uint64_t(x + 1) * historyGraphSlots % graphWidth != 0);
    uint32_t total = 0;
    for (uint32_t slot = first; slot < end; ++slot)
      total += historyCountAt(historyGraphStart + slot);
    return total;
  }
  const uint32_t slot = uint32_t(x) * historyGraphSlots / graphWidth;
  return historyCountAt(historyGraphStart + slot);
}

void prepareGraphData() {
  graphPeak = 1.f;
  historyGraphPeak = 1;
  memset(historyGraphValues, 0, sizeof historyGraphValues);
  historyGraphTimeValid = false;
  historyGraphStart = 0;
  historyGraphEndEpoch = 0;
  historyGraphSlots = 0;
  if (displayView == 0) {
    for (unsigned i = 0; i < liveTraceSamples; ++i) {
      const uint8_t value = trace[i];
      const float score = value ? float(value - 1) / 104.f : 0.f;
      if (score > graphPeak) graphPeak = score;
    }
    return;
  }

  const time_t epoch = time(nullptr);
  if (epoch < 1700000000 || displayView > 4) return;
  constexpr uint32_t durations[] = {0, 3600, 21600, 86400, 604800};
  const uint32_t duration = durations[displayView];
  const uint32_t unit = displayView == 1 ? 600 : displayView <= 3 ? 3600 : 86400;
  const int64_t localNow = int64_t(epoch) + CSI_UTC_OFFSET_SECONDS;
  const int64_t localEnd = (localNow / unit + 1) * unit;
  historyGraphEndEpoch = uint32_t(localEnd - CSI_UTC_OFFSET_SECONDS);
  const int64_t startEpoch = localEnd - duration - CSI_UTC_OFFSET_SECONDS;
  historyGraphStart = uint32_t(startEpoch / 600);
  historyGraphSlots = duration / 600;
  historyGraphTimeValid = true;

  for (unsigned x = 0; x < graphWidth; ++x)
    historyGraphPeak = max(historyGraphPeak, historyValueAtPixel(x));
  for (unsigned x = 0; x < graphWidth; ++x)
    historyGraphValues[x] = min<uint64_t>(graphValueMax,
        uint64_t(historyValueAtPixel(x)) * graphValueMax / historyGraphPeak);
}

bool chart() {
  constexpr uint8_t paper = 0x00;
  constexpr uint8_t line = 0x1f;
  constexpr uint8_t thresholdLine = 0xff;
  prepareGraphData();
  if (graphFrameValid || !graphFullRedrawRow) {
    memset(nextGraphMask, 0, graphMaskBytes);
    const unsigned ticks = displayView == 0 ? 4 : displayView == 1 ? 6 :
                           displayView == 2 ? 6 : displayView == 3 ? 24 : 7;
    for (unsigned tick = 0; tick <= ticks; ++tick) {
      const unsigned x = tick * (graphWidth - 1) / ticks;
      for (unsigned y = 0; y < graphHeight; ++y)
        setGraphColor(y * graphWidth + x, graphGridColor);
    }
    if (displayView == 0) {
      int previous = 0;
      for (unsigned x = 0; x < graphWidth; ++x) {
        const unsigned sample = x * (liveTraceSamples - 1) / (graphWidth - 1);
        const int value = trace[(pos + sample) % liveTraceSamples];
        if (value) {
          const float score = float(value - 1) / 104.f;
          const int level = constrain(int(score / graphPeak * graphValueMax), 1,
                                      int(graphValueMax));
          const int low = previous ? min(previous, level) : level;
          const int high = max(previous, level);
          for (int y = low; y <= high; ++y)
            setGraphColor((graphHeight - y) * graphWidth + x, line);
          previous = level;
        } else {
          previous = 0;
        }
      }
      if (reading.threshold >= 0.f && reading.threshold <= 1.f) {
        const unsigned thresholdValue = max(1, int(reading.threshold / graphPeak *
                                                    graphValueMax));
        const unsigned row = graphHeight - min(thresholdValue, graphHeight - 1);
        for (unsigned x = 0; x < graphWidth; ++x)
          if ((x % 10) < 6) setGraphColor(row * graphWidth + x, thresholdLine);
      }
    } else {
      for (unsigned x = 0; x < graphWidth; ++x) {
        bool inBar = true;
        if (displayView != 4 && historyGraphSlots) {
          const uint32_t slot = uint32_t(x) * historyGraphSlots / graphWidth;
          const unsigned slotStart = slot * graphWidth / historyGraphSlots;
          const unsigned slotEnd = (slot + 1) * graphWidth / historyGraphSlots;
          inBar = slotEnd - slotStart < 2 || x + 1 < slotEnd;
        }
        if (!inBar) continue;
        const unsigned level = historyGraphValues[x];
        for (unsigned y = 0; y < level; ++y)
          setGraphColor((graphHeight - 1 - y) * graphWidth + x, line);
      }
    }
  }
  if (!graphFrameValid) {
    if (!digitalRead(36)) return false;
    display.startWrite();
    for (unsigned y = 0; y < graphHeight; ++y) pushGraphSpan(y, 0, graphWidth);
    display.endWrite();
    graphFullRedrawRow = 0;
    rememberGraphFrame();
    graphFrameValid = true;
    return true;
  }

  // Paint the new trace before erasing stale pixels so a moving line never
  // vanishes while the LCD receives the update row by row.
  display.startWrite();
  for (int y = 0; y < graphHeight; ++y) {
    if (!digitalRead(36)) {
      display.endWrite();
      graphFrameValid = false;
      return false;
    }
    const size_t row = size_t(y) * graphWidth;
    int x = 0;
    while (x < int(graphWidth)) {
      size_t pixel = row + x;
      if (graphColor(nextGraphMask, pixel) == paper ||
          graphColor(nextGraphMask, pixel) == graphColor(displayedGraphMask, pixel)) {
        ++x;
        continue;
      }
      int first = x++;
      while (x < int(graphWidth)) {
        pixel = row + x;
        if (graphColor(nextGraphMask, pixel) == paper ||
            graphColor(nextGraphMask, pixel) == graphColor(displayedGraphMask, pixel))
          break;
        ++x;
      }
      pushGraphSpan(y, first, x - first);
    }
  }
  for (int y = 0; y < graphHeight; ++y) {
    if (!digitalRead(36)) {
      display.endWrite();
      graphFrameValid = false;
      return false;
    }
    const size_t row = size_t(y) * graphWidth;
    int x = 0;
    while (x < int(graphWidth)) {
      size_t pixel = row + x;
      if (graphColor(nextGraphMask, pixel) != paper || graphColor(displayedGraphMask, pixel) == paper) {
        ++x;
        continue;
      }
      int first = x++;
      while (x < int(graphWidth)) {
        pixel = row + x;
        if (graphColor(nextGraphMask, pixel) != paper || graphColor(displayedGraphMask, pixel) == paper)
          break;
        ++x;
      }
      pushGraphSpan(y, first, x - first);
    }
  }
  display.endWrite();
  rememberGraphFrame();
  return true;
}
void drawAxes() {
  constexpr uint16_t axisInk = 0xffff;
  prepareGraphData();
  display.setTextSize(1);
  display.setTextColor(axisInk, 0x0000);
  const int axisY = graphTop + graphHeight;
  display.drawFastHLine(30, axisY, graphWidth, axisInk);
  display.drawFastVLine(30, graphTop, graphHeight + 1, axisInk);
  char topLabel[12];
  if (displayView == 0) snprintf(topLabel, sizeof topLabel, "%.2f", double(graphPeak));
  else snprintf(topLabel, sizeof topLabel, "%lu", (unsigned long)historyGraphPeak);
  display.fillRect(0, graphTop, 28, 11, 0x0000);
  display.setCursor(0, graphTop + 2);
  display.print(topLabel);
  display.drawFastHLine(26, graphTop, 4, axisInk);
  display.fillRect(0, axisY - 8, 28, 10, 0x0000);
  display.setCursor(0, axisY - 8);
  display.print("0");
  display.drawFastHLine(26, axisY, 4, axisInk);

  const unsigned ticks = displayView == 0 ? 4 : displayView == 1 ? 6 :
                         displayView == 2 ? 6 : displayView == 3 ? 24 : 7;
  const uint32_t duration[] = {0, 3600, 21600, 86400, 604800};
  const uint32_t step = displayView == 1 ? 600 : displayView == 2 ? 3600 :
                        displayView == 3 ? 3600 : displayView == 4 ? 86400 : 0;
  const time_t windowEnd = historyGraphEndEpoch;
  for (unsigned i = 0; i <= ticks; ++i) {
    const int xPos = 30 + i * (graphWidth - 1) / ticks;
    display.drawFastVLine(xPos, axisY - 2, 5, axisInk);
    char label[12];
    if (displayView == 0) {
      const char *labels[] = {"30s", "22s", "15s", "7s", "now"};
      strlcpy(label, labels[i], sizeof label);
    } else if (!historyGraphTimeValid) {
      strlcpy(label, "--", sizeof label);
    } else {
      const time_t stamp = windowEnd - duration[displayView] + i * step;
      int64_t localStamp = int64_t(stamp) + CSI_UTC_OFFSET_SECONDS;
      const time_t localEpoch = time_t(localStamp);
      struct tm local{};
      gmtime_r(&localEpoch, &local);
      if (displayView == 4)
        strftime(label, sizeof label, "%a", &local);
      else if (displayView == 3 && (i == 0 || i == ticks))
        strftime(label, sizeof label, "%m/%d", &local);
      else if (displayView == 1)
        strftime(label, sizeof label, "%H:%M", &local);
      else
        strftime(label, sizeof label, "%H:00", &local);
    }
    if (displayView == 3 && i % 6 != 0 && i != ticks) continue;
    if (displayView == 4 && i == ticks) continue;
    const int textWidth = display.textWidth(label);
    const int labelX = displayView == 4
        ? 30 + (2 * i + 1) * (graphWidth - 1) / (2 * ticks) : xPos;
    const int x = constrain(labelX - textWidth / 2, 30, 310 - textWidth);
    display.fillRect(x, axisY + 4, textWidth, 9, 0x0000);
    display.setCursor(x, axisY + 5);
    display.print(label);
  }
}
