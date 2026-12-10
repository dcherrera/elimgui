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
