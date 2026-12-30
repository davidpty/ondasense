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
PY
"$work/replay" < "$work/test.csv" | grep -x '999,empty,0,0,0'
