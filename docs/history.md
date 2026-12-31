# OndaSense activity history

## Flash layout

The classic ESP32 uses 4 MiB of flash. The bootloader starts at `0x1000`
and the partition table at `0x8000`. There is one application and no OTA slot.

| Name | Type / subtype | Offset | Size | End (exclusive) |
|---|---|---:|---:|---:|
| nvs | data / nvs | 0x9000 | 0x7000 (28 KiB) | 0x10000 |
| factory | app / factory | 0x10000 | 0x280000 (2.5 MiB) | 0x290000 |
| spiffs | data / spiffs | 0x290000 | 0x160000 (1408 KiB) | 0x3F0000 |
| coredump | data / coredump | 0x3F0000 | 0x10000 (64 KiB) | 0x400000 |

The firmware finds the `spiffs` partition by label and subtype, checks its
address and size and passes the verified partition to the LittleFS driver. PlatformIO's Arduino
builder normally adds `boot_app0.bin` at `0xe000`. The post-build script
removes that OTA initializer from the upload map to protect expanded NVS.

## Upgrading an existing device

The original NVS occupies `0x9000–0xdfff`. The two sectors at `0xe000–0xffff`
formerly held OTA metadata. Parts of the old application and filesystem overlap
the new LittleFS area. A normal upload alone can leave incompatible contents.

These instructions apply to the original OndaSense layout on an unencrypted
4 MiB ESP32. For flash encryption, secure boot or custom partitions, use the
device's provisioning and recovery process. Keep your private `config.h`
and backups outside version control. Flash images contain credentials.

### Back up and verify

Use Bash in the repository root, PlatformIO and esptool 5. Replace the port
and set `ENV` to `cyd`, `cyd-ha` or `headless` as appropriate. Disconnect the
serial monitor first. Confirm the connected chip and flash size.

```sh
set -e
umask 077
PORT=/dev/ttyUSB0
ENV=cyd
BACKUP=$(mktemp -d "$HOME/ondasense-backup.XXXXXXXX")
echo "$BACKUP"
cp config.h "$BACKUP/config.h"
esptool --chip esp32 --port "$PORT" flash-id
esptool --chip esp32 --port "$PORT" --after no-reset read-flash 0 0x400000 "$BACKUP/flash.bin"
test "$(wc -c < "$BACKUP/flash.bin")" -eq 4194304
esptool --chip esp32 --port "$PORT" --after no-reset verify-flash 0 "$BACKUP/flash.bin"
dd if="$BACKUP/flash.bin" of="$BACKUP/nvs.bin" bs=4096 skip=9 count=5
test "$(wc -c < "$BACKUP/nvs.bin")" -eq 20480
sha256sum "$BACKUP/flash.bin" "$BACKUP/nvs.bin" > "$BACKUP/SHA256SUMS"
sha256sum -c "$BACKUP/SHA256SUMS"
pio run -e "$ENV"
python3 tools/verify_partitions.py "$ENV"
```

If the original installation uses saved Wi-Fi credentials without `config.h`,
omit the copy command and prepare a private configuration for the new build.
The new firmware starts with empty history. The old ten-minute buckets remain
in the full backup. No minute observations are inferred from them.

### Install and restore settings

**The following commands erase the entire device.** Proceed only after
verifying the backup and build. Keep the bootloader active until the final
write. The five original NVS pages retain their addresses. The two new pages
remain erased for initialization. This preserves the page image with `motion`
preferences, `csilab` orientation, ESPectre settings and saved Wi-Fi credentials.
Old `histv2` through `histv5` and `lastMotion` keys may remain unused.

```sh
sha256sum -c "$BACKUP/SHA256SUMS"
esptool --chip esp32 --port "$PORT" --after no-reset erase-flash
esptool --chip esp32 --port "$PORT" --after no-reset write-flash 0x9000 "$BACKUP/nvs.bin"
esptool --chip esp32 --port "$PORT" --after no-reset verify-flash 0x9000 "$BACKUP/nvs.bin"
esptool --chip esp32 --port "$PORT" write-flash --flash-size 4MB \
  0x1000 ".pio/build/$ENV/bootloader.bin" \
  0x8000 ".pio/build/$ENV/partitions.bin" \
  0x10000 ".pio/build/$ENV/firmware.bin"
```

The partition geometry was checked on the host. NVS initialization and
settings restoration still need device validation. If the old pages are corrupt
or incompatible, repeat the clean installation without the two NVS commands
and manually reprovision credentials, detector settings and orientation.

### Initialize or recover LittleFS

On first boot the firmware initializes a blank LittleFS partition automatically.
If mounting fails, it checks every byte of the verified partition for the
erased value 0xff before formatting. Any programmed byte or read failure
prevents formatting. A failed mount on a populated partition leaves the
data available for recovery. The dashboard and CYD show a storage error
in the historical views. The first completed UTC minute is recorded after
clock synchronization.

For an unexpected failure, preserve the partition before recovery. To start
over with empty history, explicitly erase only the verified LittleFS region
using the command below. This permanently deletes all history.

```sh
esptool --chip esp32 --port "$PORT" erase-region 0x290000 0x160000
```

Check the storage status after time synchronization and the first completed
minute. Confirm the detector mode, threshold, hit count and orientation.

Subsequent updates on the **same layout** use

```sh
pio run -e "$ENV" -t upload --upload-port "$PORT"
```

To roll back, restore the verified original full image as a unit. This also
restores the original application and history.

```sh
sha256sum -c "$BACKUP/SHA256SUMS"
esptool --chip esp32 --port "$PORT" --after no-reset write-flash 0 "$BACKUP/flash.bin"
esptool --chip esp32 --port "$PORT" verify-flash 0 "$BACKUP/flash.bin"
```

## Configuration and access

`HISTORY_RETENTION_DAYS` defaults to 31 and accepts 1–31. The build checks
the range. The worker requires eight blocks per possible daily file plus
16 blocks of reserve. `HISTORY_EXPORT_ENABLED` defaults to `true`. Both
defaults work with existing private configurations. The interval is fixed
at one UTC minute. `CSI_UTC_OFFSET_SECONDS` affects local labels, peak hour,
CSV timestamps, and CSV date ranges.

The `cyd` and `cyd-ha` environments supply the dashboard and ntfy, including
with `CSI_DISPLAY_ENABLED=0`. The sensing-only `headless` and `compat`
environments record locally. The baseline comparison build has no detector.
ESPectre 3.2.3 uses CSI frame fields absent from platform 7, so `compat`
now uses the project's platform 9 with explicit C++17.

The dashboard uses the existing local HTTP service. Keep access on a trusted
network. The history reset requires confirmation, a same-origin POST and
a single-use token valid for 30 seconds. The token protects against accidental
requests. Anyone with dashboard access can request a token.

## Daily files and recovery

Files are stored as `/history/YYYYMMDD.bin` relative to the LittleFS root.
The slot time is midnight UTC plus its zero-based position in minutes.
The worker appends one completed record and checks the write, synchronization
and close. Missing positions within a day are all-zero slots. Days with no
records need no file. A valid record with zero coverage describes an observed
interruption. Missing slots and corrupt records are skipped in exports.

The default window covers the latest 44,640 completed minutes. The oldest
overlapping day remains until it falls entirely outside the window. Up to
32 daily files can coexist. SNTP establishes the first valid clock. The device
continues using its clock during temporary Wi-Fi loss.

The recorder measures elapsed time with the 64-bit ESP timer. It checks the
wall-clock offset each second and on synchronization. A shift of at least
one second discards the ambiguous partial minute, marks the next record
and suspends expiration until another stable synchronization. A duplicate
or earlier position in an existing file is rejected. Future files can remain
after a correction. A long outage creates no backfill for missing days.

A low-priority task owns all filesystem operations. It consumes a bounded
eight-record queue, rebuilds the summary in slices of 64 slots and updates
rolling totals after commits. One network transfer can run alongside the
display query. Slow downloads use nonblocking socket writes and a five-second
stall timeout. Failed writes retry at 30-second intervals. Queue overflow
drops new records and increments the failure count. A reset cancels transfers,
clears pending writes and invalidates cached plots.

The next append truncates a partial tail. A short header can be recreated.
An incompatible or corrupt complete header is preserved and rejected. Corrupt
slots are skipped while other readable records remain available. LittleFS
provides copy-on-write recovery. A power cut can lose the unfinished minute
or pending writes that have yet to synchronize.

## Binary format

All multibyte integers use little-endian order. Each 32-byte header contains

| Offset | Content |
|---|---|
| 0–3 | ASCII `ONDA` |
| 4–7 | Format 1, quantization 1, header size 32, record size 20 |
| 8–11 | Unsigned UTC day number since 1970-01-01 |
| 12–15 | ESPectre major, minor, patch and integration revision (3, 2, 3, 1) |
| 16–29 | Reserved zero bytes |
| 30–31 | CRC over bytes 0–29 |

Each 20-byte record contains

| Offset | Field | Meaning |
|---|---|---|
| 0 | motionCount | Confirmed IDLE-to-MOTION transitions, capped at 254 |
| 1 | motionSeconds | Valid motion duration rounded to 0–60 seconds |
| 2–3 | peakProbability, averageProbability | Maximum and time-weighted mean score |
| 4–11 | turbulence, autocorrelation, zeroCrossingRate, displacementRatio, channelSpread, innovationEnergy, excessPath, kendallLag | Motion-only feature summaries |
| 12 | averageRssi | Signed mean dBm, −128 unavailable |
| 13 | rssiVariation | Population standard deviation, half-dB steps |
| 14 | environmentalBaseline | Mean score during valid idle time |
| 15 | coverage | Valid time as a percentage of the minute |
| 16 | flags | Conditions and detector mode |
| 17 | quality | Validity and mixed-mode indicators |
| 18–19 | crc16 | CRC over bytes 0–17 |

CRC-16/CCITT-FALSE uses polynomial `0x1021`, initial value `0xffff`, no
reflection and no final XOR. The check value for `123456789` is `0x29b1`.
Unsigned measurement code 255 means unavailable. Probabilities use 0–254
for 0–1. Positive coverage rounds to at least 1%. Zero coverage makes
events and duration unavailable. These fields are zero in the binary slot
and empty in CSV.

Flag bits 0–7 indicate calibration, Wi-Fi interruption, restart, significant
time correction, configuration change, High Accuracy, saturation and reserved
legacy status. Quality bits 0–4 indicate mixed mode, missing or stale input,
dropped evaluations, partial coverage and an unknown starting state. Other
quality bits are reserved. Mixed-mode minutes retain counts, duration,
coverage and RSSI. Probability, baseline and features are unavailable.
The configuration flag identifies a change during the interval. Threshold
and hit count are outside the record.

## Detector measurements and quantization

The reproducible PlatformIO patch captures each admitted CSI evaluation
after the pipeline updates its effective motion state. It copies the eight
High Accuracy inputs before inference and uses Lightweight's two existing
getters. The radio callback remains unchanged. Calibration intercepts packets
before the measurement hook. Both detectors use sigmoid scores on a 0–1 scale.
Their models and calibration behavior differ. Probability reflects model
confidence and carries no physical intensity unit.

The sampler uses the packet's monotonic arrival time. Runtime readiness,
connection, calibration status and a fresh valid detector window gate samples.
Repeated polling cannot add observations. A score is held until the next
evaluation, with a limit of 1.25 configured evaluation intervals (312.5 ms
at the default cadence). The extra quarter interval allows for packet jitter.
Stale intervals are excluded. A gap breaks state continuity. A first motion
sample after a gap contributes duration but requires a new observed transition
to count an event. Continuous motion across a minute boundary remains one event.

Peak and mean scores include idle time. Mean RSSI and its standard deviation
use the admitted packet at each evaluation, weighted by valid elapsed time.
The idle mean indicates local background disturbance without affecting detection.
Features use motion time only so that short movements retain their signal.
The minute summary loses individual waveforms, event ordering and most
within-minute variation. No training, labeling or raw-frame history is needed.

For each valid feature, transform the input before taking its time-weighted
mean. For positive log scale *s*, use `log1p(x/s)`. Otherwise use the
identity. The four log-scaled upper bounds are the ESPectre model's training
mean plus six standard deviations. Bounded rates and subband participation
use their natural ranges. Signed autocorrelation can clip outside its range
with sparse pairs. Saturated measurements set flag bit 6.

| Feature in CSV order | Modes | Log scale | Transformed bounds |
|---|---|---:|---|
| turb_iqr_over_mean_aggr | LW, HA | 0.163057148 | 0 to 0.619058907 + 6 × 0.409672976 |
| turb_autocorr | LW, HA | 0 | −1 to 1 |
| turb_zcr | HA | 0 | 0 to 1 |
| l1_delta_lag_ratio | HA | 0.487164617 | 0 to 1.24240279 + 6 × 0.23176907 |
| chan_shape_spread_subband | HA | 0 | 0 to 1 |
| chan_shape_coherent_innovation_energy | HA | 0.00486645009 | 0 to 0.190627187 + 6 × 0.386484027 |
| chan_shape_excess_path | HA | 0.0126427133 | 0 to 0.374663502 + 6 × 0.406640738 |
| chan_shape_subband_kendall_lag_excess | HA | 0 | 0 to 1 |

Encode the bounded mean as `round(254*(mean-low)/(high-low))`. Decode
with `low + code*(high-low)/254`, then use `s*expm1(value)` for logged
features. CSV values represent transformed-domain means converted back
to the original units. The six HA-only inputs require computations absent
from Lightweight and remain empty there. The adjustable threshold has no
effect on quantization constants.

## Queries and diagnostics

## Laptop capture

`python3 tools/capture.py derived --port /dev/ttyUSB0 --out trial-dir` enables
an opt-in serial record for each detector evaluation. The `D` CSV rows contain
device microseconds, mode, readiness, debounced motion state, score, threshold,
RSSI, input count and up to eight detector inputs. The fixed input columns are
empty when the active detector does not provide that input or is not ready.
Queue overflows emit `D_DROP` rows. Serial commands `V` and `v` enable and
disable this stream.

The tool accepts freeform labels in its terminal and stores them in
`labels.csv`, aligned to device microseconds using the latest device and host
timestamps. Detector capture leaves sensing active.

Raw collection uses `POST /api/capture/raw/start`, repeated
`GET /api/capture/raw/next` requests and `POST /api/capture/raw/stop`. Starting
raw collection pauses sensing; stopping it resumes the prior sensing setup.
Each response body is a concatenation of ESPectre raw CSI HTTP frame prefixes,
version-8 record headers and normalized interleaved I/Q payloads. The response
headers report whether capture remains active and the number of queue drops.
The laptop tool saves the byte stream as `raw_csi.bin` and writes decoded
per-packet metadata and payload bytes as hexadecimal to `raw_csi.csv`.

Run `python3 tools/capture.py decode raw_csi.bin` to regenerate the metadata
CSV. The tool creates `labels.csv` for raw trials too. If the device loses
Wi-Fi, ESPectre ends raw collection; the next response reports that the session
is inactive. Start a new session after Wi-Fi recovers.

`GET /api/history?v=0&m=0` returns the 15-minute event view as a `bars` array
of `[offset_seconds, duration_seconds, count]` entries. New observations use
15-second RAM buckets; complete pre-boot minutes use their stored one-minute
counts. Other requests return an epoch-second end, bin step in seconds and a
`history` array. Views 1–5 select 1H, 6H, 24H, 7D and 31D. Metrics 0–4 select
events, seconds, peak probability percent, average probability percent and
coverage percent. Bins sum counts and duration, take the maximum peak, weight
average probability by recorded coverage and divide coverage by elapsed bin
length. An entirely missing bin returns `null`. A bin spanning detector modes
has no comparable probability.

`GET /api/history.csv` streams retained records. Append
`?from=20261201&to=20261231` for inclusive local dates. Each row includes
UTC time, format, quantization, ESPectre version, detector mode, decoded
measurements, flags, quality and CRC. CSV probabilities are fractions.
Pandas can read the result with `pd.read_csv("ondasense.csv", parse_dates=["utc"])`.

The `storage` object in `/api/status` and optional `/api/telemetry` reports
mount state, capacity, bounds, interval, retention, record count, current
minute coverage, last write time, failures, corrupt slots, write timing and
dropped evaluations. The `clock_ready` field reports whether history has a
valid UTC minute. The `mount_error`, `format_attempted` and `format_error`
fields report initialization results for this boot. Zero indicates success
for an attempted operation. Counts describe CRC-valid records, including explicit
zero-coverage intervals. The `indexing` flag indicates a partial startup
summary. Live activity time is precise to seconds. Recovered activity time
uses the latest recorded motion minute.

## Host verification and limits

Run `bash tools/check.sh` for the host tests. After building, run
`python3 tools/verify_partitions.py` and `bash tools/history_detector.sh`.
Pass the path to an unpatched ESPectre 3.2.3 `src` directory to the latter
to compare scores and states. The optional LittleFS test requires
`littlefs-python` and runs with `python3 tools/history_littlefs.py`.

A full day uses 28,832 bytes including its header. The rolling raw payload
is 892,800 bytes. Thirty-two full files use 922,624 bytes before filesystem
overhead. With 352 blocks of 4096 bytes and the installed framework's
128-byte read/write and 512-byte cache settings, the host simulation used
260 blocks (1,064,960 bytes) at peak. The remaining 92 blocks provide
376,832 bytes for growth and garbage collection.

One sync per minute keeps the loss window short. In a 34-day simulation
of 48,960 records, LittleFS programmed 110,747,520 bytes and erased 50,105
blocks. This is about 2,262 programmed bytes per 20-byte record, or 113×
write amplification. The most-used block saw 664 erases. The simulator
omits ESP32 VFS modification-time writes, flash timing and hardware endurance.
Measure wear and heap on a device before making lifetime estimates.

Synthetic replay produced matching scores and states in 476 evaluations
per mode, with no clipping in the tested ranges. Installation-specific
distributions and detection performance require physical testing. Check
timing, free heap, Wi-Fi reconnects, ntfy, live and historical touchscreen
views, CSV cancellation, time corrections, reboot recovery and power cuts.

### Build comparison

PlatformIO reports the following application and static RAM use in bytes.
The builds used the same local configuration and toolchain for each
comparable environment. The binary image includes additional packaging
overhead. The CYD factory image is 1,481,248 bytes against a 2,621,440-byte
limit.

| Environment | Application before | Application after | Static RAM before | Static RAM after |
|---|---:|---:|---:|---:|
| baseline | 960,943 | 960,943 | 50,468 | 50,468 |
| headless | 1,086,379 | 1,153,538 | 50,988 | 53,228 |
| cyd and cyd-ha | 1,394,131 | 1,453,211 | 93,276 | 84,212 |
| compat | Build failed | 1,153,538 | — | 53,228 |

The worker allocates an 8 KiB task stack and a queue with 192 bytes of record
payload plus FreeRTOS bookkeeping. LittleFS needs its mount and file caches,
including approximately 512 bytes per open file. The sample buffer, plot
cache and transfer buffer are static. The old NVS history array and snapshot
are gone. The detector adds two getter reads in Lightweight and an eight-float
copy in High Accuracy, with one bounded sample per evaluation. The additional
runtime heap and timing costs remain estimates until measured on hardware.
