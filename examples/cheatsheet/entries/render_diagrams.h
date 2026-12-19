/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file render_diagrams.h
 * @brief Live render functions for the cheatsheet's Diagrams category: a
 *        flowchart from mermaid-style text, an xy chart, a timeline, a gantt
 *        chart, and the inline error box bad text gets.
 *
 * @status Cheatsheet content (diagrams). Not library API.
 * @issues None
 * @todo None
 */
#ifndef CHEAT_RENDER_DIAGRAMS_H
#define CHEAT_RENDER_DIAGRAMS_H

#include <eli/elimgui.h>

/** A flowchart with every shape and edge style. */
static void cheat_render_diagram_flowchart(void)
{
    eli_diagram("##cheat_flow",
                "graph TD\n"
                "  A[Run submitted] --> B{Tagged?}\n"
                "  B -->|yes| C[Scheduler] --> D((Node))\n"
                "  B -- no --> E([Refused])\n"
                "  D -.-> F[[Ingest]] ==> G(Research view)\n",
                eli_make_vec2(0.0f, 0.0f));
}

/** Text outside the subset: the error box names line and column. */
static void cheat_render_diagram_errors(void)
{
    eli_diagram("##cheat_bad", "graph TD\n  A --> \n  B -> C\n  subgraph x\n",
                eli_make_vec2(0.0f, 0.0f));
}

/** An xy chart from text, drawn by the chart widgets. */
static void cheat_render_diagram_xychart(void)
{
    eli_diagram("##cheat_xy",
                "xychart-beta\n"
                "  title \"Final val_bpb by arm\"\n"
                "  x-axis [baseline, L1, L2, L3]\n"
                "  y-axis \"val_bpb\" 2.4 --> 3.0\n"
                "  bar [2.65, 2.61, 2.58, 2.63]\n"
                "  line [2.66, 2.60, 2.62, 2.60]\n",
                eli_make_vec2(0.0f, 220.0f));
}

/** Periods with events, grouped in sections. */
static void cheat_render_diagram_timeline(void)
{
    eli_diagram("##cheat_tl",
                "timeline\n  title Assay rollout\n  section Build\n"
                "    12-03 : store : writer\n    12-05 : mirror\n  section Use\n"
                "    12-08 : Research view : charts\n          : picker\n",
                eli_make_vec2(0.0f, 0.0f));
}

/** Tasks with tags, `after` chains, durations and a milestone. */
static void cheat_render_diagram_gantt(void)
{
    eli_diagram("##cheat_gantt",
                "gantt\n  title Charts plan\n  dateFormat YYYY-MM-DD\n"
                "  section Charts\n    Core + line :done, p1, 2026-12-10, 1d\n"
                "    Scatter + heat :active, p3, after p1, 2d\n"
                "  section Diagrams\n    Flowchart :crit, p4, after p3, 3d\n"
                "    Release :milestone, after p4, 0d\n",
                eli_make_vec2(0.0f, 0.0f));
}

#endif /* CHEAT_RENDER_DIAGRAMS_H */
