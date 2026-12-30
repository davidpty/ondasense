#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# Compare the instrumented source with the same dependency before applying
# the patch. An unpatched ESPectre 3.2.3 source directory may be supplied.
src=.pio/libdeps/cyd/ESPectre/src
versions=(patched)
if [[ $# -gt 0 ]]; then versions=(original patched); fi
for version in "${versions[@]}"; do
    root=$src
    flags=(-DHISTORY_HOOK)
    if [[ $version == original ]]; then
        root=${1:-$src}
        flags=()
    fi
    g++ -std=c++17 -O2 -Iinclude -I"$root" "${flags[@]}" tools/history_detector.cpp \
        "$root"/core/{base_detector,espectre_log,filtered_turbulence_ring,filters,lightweight_detector,high_accuracy_detector}.cpp \
        -o "$work/$version"
    "$work/$version" > "$work/$version.txt"
done
if [[ $# -gt 0 ]]; then
    cmp "$work/original.txt" "$work/patched.txt"
    echo "Detector scores and states agree"
fi
