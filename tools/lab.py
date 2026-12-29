"""Record CSI Lab CSV, validate sequences and summarize labeled trials."""
import argparse
import collections
import csv
import statistics
import time
from pathlib import Path


def capture(args):
    import serial
    args.file.parent.mkdir(parents=True, exist_ok=True)
    with args.file.open("x") as out, serial.Serial() as port:
        port.port = args.port
        port.baudrate = 921600
        port.timeout = 1
        port.dtr = port.rts = False
        port.open()
        start = time.monotonic()
        sent = False
        try:
            while not args.seconds or time.monotonic() - start < args.seconds:
                line = port.readline().decode("ascii", errors="replace")
                if not line.startswith(("S,", "R,", "E,", "#")):
                    continue
                if not sent and line.startswith("S,") and (
                    not args.wait_ready or line.split(",")[4:5] in (["IDLE"], ["MOTION"])
                ):
                    port.write(args.keys.encode("ascii"))
                    sent = True
                out.write(line)
                if not line.startswith("R,"):
                    print(line.strip())
                    out.flush()
        except KeyboardInterrupt:
            pass


def analyze(path):
    with path.open() as stream:
        return _summarize(csv.reader(stream))


def _summarize(rows):
    states = collections.defaultdict(collections.Counter)
    distances = collections.defaultdict(list)
    scores = collections.defaultdict(list)
    ready_ms = collections.Counter()
    rises = collections.Counter()
    prev = last_sample = None
    missing = resets = bad = 0
    for row in rows:
        if not row or row[0] not in ("S", "R"):
            continue
        try:
            seq = int(row[2])
            label = row[3]
            if row[0] == "S":
                if len(row) not in (23, 25):
                    raise ValueError
                timestamp = int(row[1])
                label = f"{label}/{row[5]}"
                if row[4] in ("MOTION", "IDLE"):
                    if last_sample is not None:
                        prev_label, prev_ms, prev_state, prev_seq = last_sample
                        elapsed = timestamp - prev_ms
                        if prev_label == label and 0 < elapsed < 200 and prev_seq + 1 == seq:
                            ready_ms[label] += elapsed
                            if prev_state == "IDLE" and row[4] == "MOTION":
                                rises[label] += 1
                    last_sample = label, timestamp, row[4], seq
                    scores[label].append(float(row[7]))
                else:
                    last_sample = None
                states[label][row[4]] += 1
            else:
                if len(row) != 11 or len(bytes.fromhex(row[-1])) != 128:
                    raise ValueError
                if int(row[9]) >= 200:
                    distances[label].append(float(row[7]))
                states[label]["frames"] += 1
        except (ValueError, IndexError):
            bad += 1
            continue
        if prev is not None:
            if seq <= prev:
                resets += 1
            else:
                missing += seq - prev - 1
        prev = seq
    print(f"sequence gaps={missing} restarts/repeats={resets} malformed={bad}")
    for label, counts in states.items():
        print(label, dict(counts))
        if scores[label]:
            print(f"  motion sample fraction {counts['MOTION']/len(scores[label]):.1%}, "
                  f"median score {statistics.median(scores[label]):.4f}")
            print(f"  motion starts {rises[label]} in {ready_ms[label]/1000:.1f} contiguous ready seconds")
        if distances[label]:
            print(f"  median profile distance {statistics.median(distances[label]):.4f}")
    return missing, resets, bad


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=["record", "analyze"])
    parser.add_argument("file", type=Path)
    parser.add_argument("--port", default="/dev/ttyUSB0")
    parser.add_argument("--seconds", type=float, default=0)
    parser.add_argument("--wait-ready", action="store_true",
                        help="Delay serial controls until a valid motion window")
    parser.add_argument("--keys", default="", help="Send controls once after first sample")
    args = parser.parse_args()
    if args.action == "record":
        capture(args)
    else:
        analyze(args.file)
