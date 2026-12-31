#pragma once
constexpr unsigned graphWidth = 280;
constexpr unsigned graphHeight = 136;
constexpr unsigned graphTop = 76;
constexpr unsigned graphValueMax = graphHeight - 6;
constexpr size_t graphPixelCount = graphWidth * graphHeight;
constexpr size_t graphMaskBytes = (graphPixelCount + 3u) / 4u;
constexpr uint8_t graphGridColor = 0x49;
// Four graph colors fit in two bits, leaving 31 KB available for TLS.
uint8_t nextGraphMask[graphMaskBytes]{};
uint8_t displayedGraphMask[graphMaskBytes]{};
uint8_t historyGraphValues[graphWidth]{};
bool historyGraphGap[graphWidth]{};
uint8_t displayView = 0; // LIVE, 15M, 1H, 6H, 24H, 7D, 31D
float graphPeak = 1.f;
uint32_t historyGraphPeak = 1;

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

void prepareGraphData() {
  graphPeak = 1.f;
  historyGraphPeak = 1;
  memset(historyGraphValues, 0, sizeof historyGraphValues);
  memset(historyGraphGap, 0, sizeof historyGraphGap);
  historyGraphTimeValid = false;

  historyGraphEndEpoch = 0;
  historyGraphSlots = 0;
  if (displayView == 0)
    return;

  history::Plot plot;
  history::requestPlot(displayView, plot);
  if (plot.view != displayView || !plot.end) {
    const time_t now = time(nullptr);
    if (now >= 1700000000) {
      historyGraphEndEpoch = uint32_t(now/60)*60;
      historyGraphTimeValid = true;
    }
    return;
  }
  historyGraphEndEpoch = plot.end;
  historyGraphSlots = plot.binCount;
  historyGraphTimeValid = true;
  for (unsigned i = 0; i < historyGraphSlots; ++i)
    if (plot.bars[i].value != history::noData)
      historyGraphPeak = max(historyGraphPeak, uint32_t(plot.bars[i].value));
  for (unsigned i = 0; i < historyGraphSlots; ++i) {
    const auto &bar = plot.bars[i];
    const unsigned first = uint64_t(bar.offsetSeconds) * graphWidth / plot.durationSeconds;
    const unsigned after = uint64_t(bar.offsetSeconds + bar.durationSeconds) *
                           graphWidth / plot.durationSeconds;
    const uint8_t value = bar.value == history::noData ? 255 :
        max(1u, unsigned(uint32_t(bar.value) * graphValueMax / historyGraphPeak));
    for (unsigned x = first; x < after && x < graphWidth; ++x) {
      historyGraphValues[x] = value;
      historyGraphGap[x] = after - first >= 2 && x + 1 == after;
    }
  }
}

bool chart() {
  constexpr uint8_t paper = 0x00;
  constexpr uint8_t line = 0x1f;
  constexpr uint8_t thresholdLine = 0xff;
  prepareGraphData();
  if (graphFrameValid || !graphFullRedrawRow) {
    memset(nextGraphMask, 0, graphMaskBytes);
    const unsigned ticks = displayView ?
        history::viewProfiles[displayView - 1].durationMinutes /
            history::viewProfiles[displayView - 1].tickMinutes : 4;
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
        const unsigned thresholdValue = max(1, int(reading.threshold * graphValueMax));
        const unsigned row = graphHeight - min(thresholdValue, graphHeight - 1);
        for (unsigned x = 0; x < graphWidth; ++x)
          if ((x % 10) < 6) setGraphColor(row * graphWidth + x, thresholdLine);
      }
    } else {
      for (unsigned x = 0; x < graphWidth; ++x) {
        if (historyGraphGap[x]) continue;
        const unsigned level = historyGraphValues[x];
        if (level == 255) {
          for (unsigned y = 0; y < 4; ++y)
            setGraphColor((graphHeight - 1 - y) * graphWidth + x, graphGridColor);
          continue;
        }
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
  const char *timeframe = displayView ? history::viewProfiles[displayView - 1].name : "Live";
  display.fillRect(0, 62, 320, graphTop - 62, 0x0000);
  display.setCursor((320 - display.textWidth(timeframe)) / 2, 64);
  display.print(timeframe);
  const int axisY = graphTop + graphHeight;
  display.drawFastHLine(30, axisY, graphWidth, axisInk);
  display.drawFastVLine(30, graphTop, graphHeight + 1, axisInk);
  display.fillRect(30, axisY + 4, graphWidth, 10, 0x0000);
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

  if (!displayView) {
    const char *labels[] = {"60s", "45s", "30s", "15s", "now"};
    for (unsigned i = 0; i <= 4; ++i) {
      const int xPos = 30 + i * (graphWidth - 1) / 4;
      display.drawFastVLine(xPos, axisY - 2, 5, axisInk);
      const int width = display.textWidth(labels[i]);
      const int x = constrain(xPos - width / 2, 30, 310 - width);
      display.fillRect(x, axisY + 4, width, 9, 0x0000);
      display.setCursor(x, axisY + 5);
      display.print(labels[i]);
    }
    return;
  }
  const auto &profile = history::viewProfiles[displayView - 1];
  history::AxisMark marks[32];
  const unsigned count = history::axisMarks(displayView - 1, historyGraphEndEpoch / 60, marks);
  for (unsigned i = 0; i < count; ++i) {
    const int xPos = 30 + uint32_t(marks[i].offsetMinutes) * (graphWidth - 1) /
                             profile.durationMinutes;
    display.drawFastVLine(xPos, axisY - 2, 5, axisInk);
    if (!marks[i].label[0]) continue;
    const int textWidth = display.textWidth(marks[i].label);
    const int x = i == 0 ? xPos : i + 1 == count ? xPos - textWidth
                                                   : xPos - textWidth / 2;
    display.fillRect(x, axisY + 4, textWidth, 9, 0x0000);
    display.setCursor(x, axisY + 5);
    display.print(marks[i].label);
  }
}
