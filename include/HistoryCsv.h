#pragma once
#include "History.h"
#include <stdio.h>
#include <time.h>

namespace history {
constexpr char csvHeader[] =
    "local_time,format,quantization,espectre,mode,events,motion_seconds,peak_probability,"
    "average_probability,turb_iqr_over_mean_aggr,turb_autocorr,turb_zcr,"
    "l1_delta_lag_ratio,chan_shape_spread_subband,chan_shape_coherent_innovation_energy,"
    "chan_shape_excess_path,chan_shape_subband_kendall_lag_excess,average_rssi_dbm,"
    "rssi_stddev_db,idle_probability,coverage_pct,flags,quality,crc16\r\n";

inline size_t csvRow(char *buffer, size_t size, uint32_t minute, const HistoryRecord &r) {
  const int32_t offset = CSI_UTC_OFFSET_SECONDS;
  const time_t stamp = time_t(int64_t(minute) * 60 + offset);
  tm date{};
  gmtime_r(&stamp, &date);
  size_t n = strftime(buffer, size, "%Y-%m-%dT%H:%M:00", &date);
  if (!n)
    return 0;
  const int absoluteOffset = offset < 0 ? -offset : offset;
  const int writtenOffset = snprintf(buffer + n, size - n, "%c%02d:%02d",
                                     offset < 0 ? '-' : '+', absoluteOffset / 3600,
                                     (absoluteOffset / 60) % 60);
  if (writtenOffset < 0 || size_t(writtenOffset) >= size - n)
    return 0;
  n += writtenOffset;
  const char *mode = !r.coverage ? "" : r.quality & Mixed ? "mixed" : r.flags & High ? "HA" : "LW";
  int written =
      snprintf(buffer + n, size - n, ",%u,%u,3.2.3,%s,", formatVersion, quantizationVersion, mode);
  if (written < 0 || size_t(written) >= size - n)
    return 0;
  n += written;
  float values[] = {r.coverage ? float(r.motionCount) : NAN,
                    r.coverage ? float(r.motionSeconds) : NAN,
                    r.peakProbability == unavailable ? NAN : r.peakProbability / 254.f,
                    r.averageProbability == unavailable ? NAN : r.averageProbability / 254.f,
                    feature(0, r.turbulence),
                    feature(1, r.autocorrelation),
                    feature(2, r.zeroCrossingRate),
                    feature(3, r.displacementRatio),
                    feature(4, r.channelSpread),
                    feature(5, r.innovationEnergy),
                    feature(6, r.excessPath),
                    feature(7, r.kendallLag),
                    r.averageRssi == INT8_MIN ? NAN : float(r.averageRssi),
                    r.rssiVariation == unavailable ? NAN : r.rssiVariation / 2.f,
                    r.environmentalBaseline == unavailable ? NAN : r.environmentalBaseline / 254.f};
  for (float value : values) {
    written = isfinite(value) ? snprintf(buffer + n, size - n, "%.7g,", double(value))
                              : snprintf(buffer + n, size - n, ",");
    if (written < 0 || size_t(written) >= size - n)
      return 0;
    n += written;
  }
  written =
      snprintf(buffer + n, size - n, "%u,%u,%u,%u\r\n", r.coverage, r.flags, r.quality, r.crc16);
  return written < 0 || size_t(written) >= size - n ? 0 : n + written;
}
} // namespace history
