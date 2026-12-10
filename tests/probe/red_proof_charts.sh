#!/bin/bash
# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 David (Corey) Herrera
#
# red_proof_charts.sh — chart mutations, each through red_proof.sh (binaries
# deleted, rebuilt, run, file restored). Every line must go red.
#
# Usage: tests/probe/red_proof_charts.sh
# Exit status: 0 when every mutation went red.

set -uo pipefail
P="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/red_proof.sh"
fails=0
run() {
    echo "== $1"
    "${P}" "$2" "$3" "$4" || fails=$((fails + 1))
}
run "decimation drops the column max" include/eli/chart/eli_chart_decimate.h \
    's/if \(pts\[i\]\.y > pts\[i_max\]\.y\) i_max = i;/if (0) i_max = i;/' chart_line
run "nice steps of 2.5 instead of 2" include/eli/chart/eli_chart_scale.h \
    's/\(m <= 2\.0\) \? 2\.0/(m <= 2.0) ? 2.5/' chart_line
run "log decade ticks not major" include/eli/chart/eli_chart_scale.h \
    's/bool major = \(m == 1 &&/bool major = (m == 3 \&\&/' chart_line
run "gaps drawn through" include/eli/chart/eli_chart_line.h \
    's/if \(!isfinite\(px\) \|\| !isfinite\(py\)\) \{/if (0) {/' chart_line
run "band quads wound wrong" include/eli/chart/eli_chart_line.h \
    's/pts\[2 \* k \+ 2\], pts\[2 \* k \+ 3\],/pts[2 * k + 3], pts[2 * k + 2],/' chart_line
run "delta reference not interpolated" include/eli/chart/eli_chart_state.h \
    's/return s->ref_ys\[lo\] \+ \(s->ref_ys\[hi\] - s->ref_ys\[lo\]\) \* t;/return s->ref_ys[lo];/' chart_line
run "hidden series still drawn" include/eli/chart/eli_chart_frame.h \
    's/        c->info\.hidden\[k\] = s->hidden;\n        if \(s->hidden\)\n            continue;\n/        c->info.hidden[k] = s->hidden;\n/' chart_line
run "legend click does not flip the bit" include/eli/chart/eli_chart_frame.h \
    's/eli_storage_set_bool\(st, s->legend_key, !s->hidden\)/eli_storage_set_bool(st, s->legend_key, s->hidden)/' chart_line
run "hover never finds a sample" include/eli/chart/eli_chart_line.h \
    's/if \(d < best_d\) \{/if (d > best_d) {/' chart_line
run "scratch reallocated every frame" include/eli/chart/eli_chart_state.h \
    's/if \(n > g_eli_chart_pts_cap\) \{/if (n > 0) {/' chart_line
run "quartiles not interpolated" include/eli/chart/eli_chart_box.h \
    's/return v\[lo\] \+ \(h - \(double\)lo\) \* \(v\[lo \+ 1\] - v\[lo\]\);/return v[lo];/' chart_bars
run "whiskers reach every sample" include/eli/chart/eli_chart_box.h \
    's/double reach = 1\.5 \* /double reach = 100.0 * /' chart_bars
run "heapsort sift stops early" include/eli/chart/eli_chart_box.h \
    's/if \(!\(v\[child\] > v\[root\]\)\)\n                break;/if (child > 0) break;/' chart_bars
run "grouped bars all in one slot" include/eli/chart/eli_chart_bar.h \
    's/s->slot = g_eli_chart\.slot_count\+\+;/s->slot = 0; g_eli_chart.slot_count++;/' chart_bars
run "horizontal does not swap axes" include/eli/chart/eli_chart_category.h \
    's/return \(g_eli_chart\.flags & ELI_CHART_HORIZONTAL\) != 0;/return false;/' chart_bars
run "bars not pinned at zero" include/eli/chart/eli_chart_frame.h \
    's/return ELI_CHART_AXIS_INCLUDE_ZERO;/return ELI_CHART_AXIS_NONE;/' chart_bars
run "category hover off by one" include/eli/chart/eli_chart_category.h \
    's/int cat = \(int\)floor\(lo \+ t \* \(hi - lo\) \+ 0\.5\);/int cat = (int)floor(lo + t * (hi - lo) + 1.5);/' chart_bars
echo "red_proof_charts: ${fails} mutation(s) stayed green"
[[ ${fails} -eq 0 ]]
