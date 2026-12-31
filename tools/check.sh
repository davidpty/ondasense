#!/usr/bin/env bash
set -euo pipefail
export PYTHONDONTWRITEBYTECODE=1
cd "$(dirname "$0")/.."
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
g++ -std=c++17 -Wall -Wextra -Werror -Iinclude -DHISTORY_ROOT=\"$work/history\" \
    tools/history.cpp -o "$work/history-test"
"$work/history-test"
for source in tools/shape.cpp tools/replay.cpp; do
    g++ -std=c++17 -Wall -Wextra -Werror -Iinclude "$source" -o "$work/$(basename "$source" .cpp)"
done
"$work/shape"
python3 - "$work" <<'PY'
import sys
from pathlib import Path
from tools.lab import analyze
from tools.capture import PREFIX, RECORD, decode_raw, parse_raw_batch
import csv
import io
from types import SimpleNamespace
path = Path(sys.argv[1]) / "test.csv"
summary = "S,100,0,walk,MOTION,LW,-50,3,2," + "0," * 13 + "0\n"
summary_v2 = summary.strip() + ",100,1000\n"
raw = "R,999,1,empty,-50,6,0,0,0,1," + "0a00" * 64 + "\n"
path.write_text(summary + raw)
assert analyze(path) == (0,0,0)
path.write_text(summary_v2 + raw)
assert analyze(path) == (0,0,0)
bad = path.with_name("bad.csv")
bad.write_text(summary + raw.replace("999,1", "999,4") + "R,1,5\n")
assert analyze(bad) == (3,0,1)
payload = bytes(range(128))
prefix = PREFIX.pack(0x52505345, 1, 8, PREFIX.size, bytes(range(16)), 1,
                     RECORD.size + len(payload), 0, 1, 0, 0)
record = RECORD.pack(0x4353, 8, RECORD.size, 1, 8, 1, 64, len(payload),
                     123, 456789, 1234, 0, 6, -52, -95, 0, 1, 1, 2, 1, 1)
metadata = io.StringIO()
writer = csv.writer(metadata)
assert parse_raw_batch(prefix + record + payload, writer) == 1
decoded = next(csv.reader(io.StringIO(metadata.getvalue())))
assert decoded[1:6] == ["1", "1", "123", "456789", "1234"]
assert decoded[-1] == payload.hex()
raw_path = Path(sys.argv[1]) / "raw.bin"
csv_path = Path(sys.argv[1]) / "raw-decoded.csv"
raw_path.write_bytes(prefix + record + payload)
decode_raw.pending = b""
decode_raw(SimpleNamespace(binary=raw_path, csv=csv_path))
assert len(list(csv.reader(csv_path.open()))) == 2
try:
    parse_raw_batch(prefix + record + payload[:-1], writer)
except ValueError:
    pass
else:
    raise AssertionError("truncated CSI record accepted")
PY
"$work/replay" < "$work/test.csv" | grep -x '999,empty,0,0,0'
