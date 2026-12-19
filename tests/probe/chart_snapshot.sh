#!/bin/sh
# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 David (Corey) Herrera
#
# Render the chart gallery to PNGs (dark and light, plus a hovered dark frame)
# under tests/build/snapshots/, through tests/probe/chart_snapshot.c.
#   tests/probe/chart_snapshot.sh
set -eu
cd "$(git rev-parse --show-toplevel)"
out=tests/build/snapshots
mkdir -p "$out"
cc -std=c11 -O1 -DELI_TEST_HOSTED -Iinclude -Ivendor tests/probe/chart_snapshot.c -lm \
    -o "$out/chart_snapshot"
"$out/chart_snapshot" "$out/charts_dark.ppm" dark
"$out/chart_snapshot" "$out/charts_light.ppm" light
"$out/chart_snapshot" "$out/charts_hover.ppm" dark 200 150
"$out/chart_snapshot" "$out/charts_hover_bars.ppm" dark 150 800
"$out/chart_snapshot" "$out/charts_hover_heat.ppm" dark 700 1150
"$out/chart_snapshot" "$out/diagrams_dark.ppm" dark-diagrams 100 70
"$out/chart_snapshot" "$out/diagrams_light.ppm" light-diagrams
for f in charts_dark charts_light charts_hover charts_hover_bars charts_hover_heat diagrams_dark diagrams_light; do
    if command -v sips >/dev/null 2>&1; then
        sips -s format png "$out/$f.ppm" --out "$out/$f.png" >/dev/null
    fi
done
echo "snapshots in $out"
