#!/bin/bash
# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 David (Corey) Herrera
#
# red_proof_diagram.sh — diagram mutations, each through red_proof.sh (binaries
# deleted, rebuilt, run, file restored). Every line must go red.
#
# Usage: tests/probe/red_proof_diagram.sh
# Exit status: 0 when every mutation went red.

set -uo pipefail
P="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/red_proof.sh"
fails=0
run() {
    echo "== $1"
    "${P}" "$2" "$3" "$4" || fails=$((fails + 1))
}
D=include/eli/diagram
run "cycles not broken" ${D}/eli_diagram_flowchart_layout.h \
    's/rev\[e\] = \(v == u\) \? 2 : \(color\[v\] == 1 \? 1 : 0\);/rev[e] = (v == u) ? 2 : 0;/' diagram
run "no barycenter sweeps" ${D}/eli_diagram_flowchart_layout.h \
    's/#define ELI_DIAGRAM_SWEEPS 8/#define ELI_DIAGRAM_SWEEPS 0/' diagram
run "edge ends not clipped to the target" ${D}/eli_diagram_flowchart_layout.h \
    's/pts\[c - 1\] = eli_diagram__clip_to_node\(&ln\[ed->to\], shape_to, pts\[c - 2\]\);//' diagram
run "label scan runs past the statement" ${D}/eli_diagram_lex.h \
    's/while \(q \+ n <= lx->stmt_end && memcmp/while (q + n <= lx->len \&\& memcmp/; s/if \(q \+ n > lx->stmt_end\) \{/if (q + n > lx->len) {/' diagram
run "error columns off by one" ${D}/eli_diagram_lex.h \
    's/: at - lx->line_start\) \+ 1;/: at - lx->line_start) + 0;/' diagram
run "node limit not enforced" ${D}/eli_diagram_flowchart_parse.h \
    's/if \(f->nodes\.count >= ELI_DIAGRAM_MAX_NODES\) \{/if (0) {/' diagram
run "later shapes override the first" ${D}/eli_diagram_flowchart_parse.h \
    's/        if \(!n->shaped\) \{/        if (1) {/' diagram
run "cache never hits" ${D}/eli_diagram_cache.h \
    's/memcmp\(e->text, text, \(size_t\)len\) == 0\)\n        return false;/memcmp(e->text, text, (size_t)len) == 2)\n        return false;/' diagram
run "unused entries never freed" ${D}/eli_diagram_cache.h \
    's/    if \(keep <= 0\)\n        return;/    return;/' diagram
run "hover ignores the node boxes" ${D}/eli_diagram_flowchart_draw.h \
    's/fabsf\(p\.x - ln->x\) <= ln->w \* 0\.5f/fabsf(p.x - ln->x) <= 0.0f/' diagram
run "decimals not scaled" ${D}/eli_diagram_xychart.h \
    's/            mant = mant \* 10\.0 \+ \(double\)\(c - .0.\);\n            exp10--;/            mant = mant * 10.0 + (double)(c - 48);/' xychart
run "y range not applied" ${D}/eli_diagram_xychart.h \
    's/            eli_chart_set_y_domain\(xy->y_lo, xy->y_hi\);/            (void)0;/' xychart
run "bars drawn as lines" ${D}/eli_diagram_xychart.h \
    's/        if \(s->line\)\n            eli_chart_line/        if (!s->line)\n            eli_chart_line/' xychart
run "series length not checked" ${D}/eli_diagram_xychart.h \
    's/if \(s->count != n\) \{/if (0) {/' xychart
run "horizontal ignored" ${D}/eli_diagram_xychart.h \
    's/    xy->horizontal = eli_diagram__at_word\(lx, "horizontal"\);/    xy->horizontal = false;/' xychart
run "century years are leap" ${D}/eli_diagram_date.h \
    's/return \(y % 4 == 0 && y % 100 != 0\) \|\| y % 400 == 0;/return y % 4 == 0;/' timeline
run "weeks are five days" ${D}/eli_diagram_gantt_parse.h \
    's/\*days = unit == .w. \? v \* 7 : v;/*days = unit == 119 ? v * 5 : v;/' timeline
run "after takes the earliest end" ${D}/eli_diagram_gantt_parse.h \
    's/if \(first \|\| dep->end > \*start\)/if (first || dep->end < *start)/' timeline
run "cycles not reported" ${D}/eli_diagram_gantt_parse.h \
    's/        if \(!t->resolved\) \{\n            lx->line = t->line;/        if (0) {\n            lx->line = t->line;/' timeline
run "event lines join the first period" ${D}/eli_diagram_timeline.h \
    's/eli_diagram__tl_events\(lx, t, t->periods\.count - 1\);\n        return;/eli_diagram__tl_events(lx, t, 0);\n        return;/' timeline
run "gantt hover one row off" ${D}/eli_diagram_gantt_draw.h \
    's/int row = \(int\)floorf\(\(p\.y - m->rows_y\) \/ m->row_h\);/int row = (int)floorf((p.y - m->rows_y) \/ m->row_h) + 1;/' timeline
echo "red_proof_diagram: ${fails} mutation(s) stayed green"
[[ ${fails} -eq 0 ]]
