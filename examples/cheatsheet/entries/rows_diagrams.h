/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file rows_diagrams.h
 * @brief Cheatsheet rows for the Diagrams category. Fragment, no include guard:
 *        include inside a cheat_entry array initializer. Field order:
 *        { category, title, api, description, snippet, render }; every entry is
 *        comma-terminated.
 *
 * @status Cheatsheet content (diagrams). Not library API.
 * @issues None
 * @todo None
 */

{ "Diagrams", "Flowchart",
  "bool eli_diagram(label, text, size)\n"
  "bool eli_diagram_ex(label, text, text_len, size, flags)",
  "Mermaid-style text parsed, laid out and drawn by elimgui (pure C). Shapes "
  "[ ] ( ) { } (( )) ([ ]) [[ ]]; edges --> --- -.-> ==> <-->; labels |x| or "
  "-- x -->. Parsed only when the text changes. Hover highlights a node.",
  "eli_diagram(\"##flow\",\n"
  "    \"graph TD\\n\"\n"
  "    \"  A[Run submitted] --> B{Tagged?}\\n\"\n"
  "    \"  B -->|yes| C[Scheduler] --> D((Node))\\n\"\n"
  "    \"  B -- no --> E([Refused])\\n\",\n"
  "    eli_make_vec2(0, 0));",
  cheat_render_diagram_flowchart },

{ "Diagrams", "XY Chart",
  "eli_diagram(label, \"xychart-beta\\n...\", size)",
  "Title, x-axis categories or a numeric range, y-axis caption and range, any "
  "number of bar and line series. Drawn by the chart widgets, so it matches a "
  "hand-written eli_chart_* chart.",
  "eli_diagram(\"##xy\",\n"
  "    \"xychart-beta\\n\"\n"
  "    \"  x-axis [baseline, L1, L2, L3]\\n\"\n"
  "    \"  y-axis \\\"val_bpb\\\" 2.4 --> 3.0\\n\"\n"
  "    \"  bar [2.65, 2.61, 2.58, 2.63]\\n\",\n"
  "    eli_make_vec2(0, 220));",
  cheat_render_diagram_xychart },

{ "Diagrams", "Timeline",
  "eli_diagram(label, \"timeline\\n...\", size)",
  "Periods as boxes on an axis with their events stacked below; sections are "
  "coloured bands. A line starting with ':' adds events to the period above.",
  "eli_diagram(\"##tl\",\n"
  "    \"timeline\\n  section Build\\n\"\n"
  "    \"    12-03 : store : writer\\n    12-05 : mirror\\n\",\n"
  "    eli_make_vec2(0, 0));",
  cheat_render_diagram_timeline },

{ "Diagrams", "Gantt",
  "eli_diagram(label, \"gantt\\n...\", size)",
  "Tasks name : [done|active|crit|milestone,] [id,] [date | after id,] date | Nd | Nw. "
  "Sections band the rows; the date axis picks day, week or month ticks. "
  "Fills the width; hover a row for its dates.",
  "eli_diagram(\"##gantt\",\n"
  "    \"gantt\\n  section Charts\\n\"\n"
  "    \"    Core :done, p1, 2026-12-10, 1d\\n\"\n"
  "    \"    Heat :active, after p1, 2d\\n\",\n"
  "    eli_make_vec2(0, 0));",
  cheat_render_diagram_gantt },

{ "Diagrams", "Errors Inline",
  "int eli_diagram_errors(label, out, max)",
  "Text outside the subset never crashes: the widget draws an error box with the "
  "first errors (line, column, message) and returns false. eli_diagram_errors "
  "reads them back; ELI_DIAGRAM_NO_ERRORS_INLINE draws nothing instead.",
  "if (!eli_diagram(\"##bad\", \"graph TD\\n  A --> \\n\", eli_make_vec2(0, 0))) {\n"
  "    eli_diagram_error errs[4];\n"
  "    int n = eli_diagram_errors(\"##bad\", errs, 4);\n"
  "}",
  cheat_render_diagram_errors },
