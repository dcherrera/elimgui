/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file render_diagrams.h
 * @brief Live render functions for the cheatsheet's Diagrams category: a
 *        flowchart from mermaid-style text, and the inline error box bad text
 *        gets.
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

#endif /* CHEAT_RENDER_DIAGRAMS_H */
