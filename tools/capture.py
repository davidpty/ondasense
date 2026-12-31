#!/usr/bin/env python3
"""Capture OndaSense detector evaluations or raw CSI for laptop analysis."""
import argparse
import csv
import struct
import threading
import time
import urllib.error
import urllib.request
from pathlib import Path

PREFIX = struct.Struct("<IBBH16sQHHQQQ")
RECORD = struct.Struct("<HBBBBIHHQQIQBbbQII3B")
PREFIX_MAGIC = 0x52505345
RECORD_MAGIC = 0x4353
DERIVED_FIELDS = ["timestamp_us", "mode", "ready", "motion", "score", "threshold", "rssi_dbm",
                  "input_count", *[f"input_{i}" for i in range(8)]]
RAW_FIELDS = ["session_id", "stream_sequence", "record_sequence", "device_id",
              "device_ticks_us", "wifi_rx_timestamp_us", "flags", "channel",
              "rssi_dbm", "noise_floor_dbm", "phy_mode", "ltf_type", "channel_width",
              "subcarriers", "csi_len_bytes", "raw_drop_total", "payload_hex"]


class LabelWriter:
    """Collect freeform trial labels while a capture runs."""

    def __init__(self, path):
        self.file = path.open("w", newline="", encoding="utf-8")
        self.writer = csv.writer(self.file)
        self.writer.writerow(["device_ticks_us", "host_monotonic_ns", "label"])
        self.offset_ns = None
        self.closed = False
        self.lock = threading.Lock()
        self.thread = threading.Thread(target=self._read, daemon=True)
        self.thread.start()

    def observe(self, device_us, host_ns=None):
        if device_us:
            with self.lock:
                self.offset_ns = (host_ns or time.monotonic_ns()) - device_us * 1000

    def _read(self):
        while True:
            try:
                value = input("movement label (blank ignored): ").strip()
            except (EOFError, OSError):
                return
            if not value:
                continue
            host_ns = time.monotonic_ns()
            with self.lock:
                if self.closed:
                    return
                device_us = 0 if self.offset_ns is None else max(
                    0, (host_ns - self.offset_ns) // 1000)
                self.writer.writerow([device_us, host_ns, value])
                self.file.flush()
            print(f"label saved at device time {device_us} us: {value}")

    def close(self):
        with self.lock:
            self.closed = True
            self.file.close()


def parse_raw_batch(data, writer, labels=None, host_ns=None):
    """Validate ESPectre framed records and write one metadata CSV row each."""
    offset = 0
    count = 0
    while offset < len(data):
        if len(data) - offset < PREFIX.size:
            raise ValueError("truncated raw CSI frame prefix")
        prefix = PREFIX.unpack_from(data, offset)
        (magic, version, record_version, prefix_len, session_id, stream_sequence,
         record_len, _flags, _fresh_total, raw_drop_total, _send_backpressure) = prefix
        if (magic, version, record_version, prefix_len) != (PREFIX_MAGIC, 1, 8, PREFIX.size):
            raise ValueError("unsupported raw CSI frame header")
        record_offset = offset + PREFIX.size
        if record_len < RECORD.size or len(data) - record_offset < record_len:
            raise ValueError("truncated raw CSI record")
        record = RECORD.unpack_from(data, record_offset)
        (record_magic, rec_version, header_len, _chip, flags, record_sequence,
         subcarriers, payload_len, device_id, device_us, wifi_rx_us, _rx_start_ns,
         channel, rssi, noise, _backpressure, _fresh_records, _accepted, phy, ltf,
         width) = record
        if record_magic != RECORD_MAGIC or rec_version != 8 or header_len != RECORD.size:
            raise ValueError("unsupported raw CSI record header")
        if record_len != RECORD.size + payload_len or payload_len != subcarriers * 2:
            raise ValueError("raw CSI record length mismatch")
        payload_start = record_offset + RECORD.size
        payload = data[payload_start:payload_start + payload_len]
        writer.writerow([session_id.hex(), stream_sequence, record_sequence, device_id,
                         device_us, wifi_rx_us, flags, channel, rssi, noise, phy, ltf,
                         width, subcarriers, payload_len, raw_drop_total, payload.hex()])
        if labels:
            labels.observe(device_us, host_ns)
        offset = record_offset + record_len
        count += 1
    return count


def http_request(url, method="GET", timeout=5):
    request = urllib.request.Request(url, method=method)
    return urllib.request.urlopen(request, timeout=timeout)


def capture_derived(args):
    try:
        import serial
    except ImportError as exc:
        raise SystemExit("Install pyserial first: python3 -m pip install pyserial") from exc
    args.out.mkdir(parents=True, exist_ok=True)
    labels = LabelWriter(args.out / "labels.csv")
    path = args.out / "detector.csv"
    start = time.monotonic()
    print(f"Writing detector evaluations to {path}; Ctrl+C stops capture.")
    try:
        port = serial.Serial()
        port.port = args.port
        port.baudrate = 921600
        port.timeout = 1
        port.write_timeout = 2
        port.dtr = port.rts = False
        port.open()
        try:
            with path.open("w", newline="", encoding="utf-8") as output:
                writer = csv.writer(output)
                writer.writerow(DERIVED_FIELDS)
                port.write(b"V")
                try:
                    while not args.seconds or time.monotonic() - start < args.seconds:
                        line = port.readline().decode("ascii", errors="replace").strip()
                        if not line.startswith("D,"):
                            continue
                        row = next(csv.reader([line]))
                        if len(row) != 17:
                            print(f"Skipping malformed detector row: {line}")
                            continue
                        writer.writerow(row[1:])
                        labels.observe(int(row[1]))
                        output.flush()
                except KeyboardInterrupt:
                    pass
                finally:
                    port.write(b"v")
        finally:
            port.close()
    finally:
        labels.close()


def capture_raw(args):
    args.out.mkdir(parents=True, exist_ok=True)
    base = args.out / "raw_csi"
    binary_path, csv_path = base.with_suffix(".bin"), base.with_suffix(".csv")
    root = args.host.rstrip("/")
    start_url = root + "/api/capture/raw/start"
    next_url = root + "/api/capture/raw/next"
    stop_url = root + "/api/capture/raw/stop"
    labels = LabelWriter(args.out / "labels.csv")
    active = False
    started = time.monotonic()
    capture_raw.last_drop_report = None
    try:
        with http_request(start_url, "POST") as response:
            active = True
            print(response.read().decode("utf-8", errors="replace"))
        with binary_path.open("wb") as binary, csv_path.open("w", newline="", encoding="utf-8") as metadata:
            writer = csv.writer(metadata)
            writer.writerow(RAW_FIELDS)
            try:
                while True:
                    with http_request(next_url, timeout=10) as response:
                        batch = response.read()
                        raw_active = response.headers.get("X-Raw-Active", "0") == "1"
                        dropped = response.headers.get("X-Raw-Dropped", "0")
                        queued = int(response.headers.get("X-Raw-Queued", "0"))
                    host_ns = time.monotonic_ns()
                    binary.write(batch)
                    records = parse_raw_batch(batch, writer, labels, host_ns)
                    if batch:
                        binary.flush()
                        metadata.flush()
                    if dropped != getattr(capture_raw, "last_drop_report", None):
                        capture_raw.last_drop_report = dropped
                        print(f"raw queue dropped packets: {dropped}")
                    active = raw_active
                    if not active and not queued and not records:
                        break
                    if not records:
                        time.sleep(0.02)
                    if args.seconds and time.monotonic() - started >= args.seconds:
                        break
            except KeyboardInterrupt:
                pass
            if active:
                with http_request(stop_url, "POST", timeout=5) as response:
                    response.read()
                active = False
            # Drain the bounded firmware queue after stopping so the last
            # accepted packets are not abandoned at the end of a trial.
            while True:
                with http_request(next_url, timeout=10) as response:
                    batch = response.read()
                    queued = int(response.headers.get("X-Raw-Queued", "0"))
                records = parse_raw_batch(batch, writer, labels, time.monotonic_ns())
                binary.write(batch)
                if batch:
                    binary.flush()
                    metadata.flush()
                if not queued and not records:
                    break
    finally:
        if active:
            try:
                with http_request(stop_url, "POST", timeout=5) as response:
                    response.read()
            except (OSError, urllib.error.URLError):
                pass
        labels.close()
    print(f"Saved {binary_path} and {csv_path}")


def decode_raw(args):
    output_path = args.csv or args.binary.with_suffix(".csv")
    with args.binary.open("rb") as binary, output_path.open("w", newline="", encoding="utf-8") as output:
        writer = csv.writer(output)
        writer.writerow(RAW_FIELDS)
        total = 0
        while data := binary.read(64 * 1024):
            # Capture chunks can end halfway through one record, so hold a
            # short tail and decode only complete frames.
            combined = decode_raw.pending + data
            complete_end = 0
            scan = 0
            while len(combined) - scan >= PREFIX.size:
                prefix = PREFIX.unpack_from(combined, scan)
                record_end = scan + PREFIX.size + prefix[6]
                if len(combined) < record_end:
                    break
                complete_end = record_end
                scan = record_end
            if complete_end:
                total += parse_raw_batch(combined[:complete_end], writer)
            decode_raw.pending = combined[complete_end:]
        if decode_raw.pending:
            raise ValueError("raw CSI file ends with a truncated frame")
    print(f"Decoded {total} packets to {output_path}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="action", required=True)
    derived = sub.add_parser("derived", help="capture detector evaluations over USB serial")
    derived.add_argument("--port", default="/dev/ttyUSB0")
    derived.add_argument("--out", type=Path, default=Path("ondasense-capture"))
    derived.add_argument("--seconds", type=float, default=0)
    raw = sub.add_parser("raw", help="capture raw CSI over the device HTTP API")
    raw.add_argument("--host", default="http://ondasense.local")
    raw.add_argument("--out", type=Path, default=Path("ondasense-capture"))
    raw.add_argument("--seconds", type=float, default=0)
    decode = sub.add_parser("decode", help="decode a raw CSI binary capture to metadata CSV")
    decode.add_argument("binary", type=Path)
    decode.add_argument("--csv", type=Path)
    args = parser.parse_args()
    if args.action == "derived":
        capture_derived(args)
    elif args.action == "raw":
        capture_raw(args)
    else:
        decode_raw.pending = b""
        decode_raw(args)


if __name__ == "__main__":
    main()
