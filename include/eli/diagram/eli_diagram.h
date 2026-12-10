/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_diagram.h
 * @brief Aggregator for the diagram category: mermaid-style text diagrams
 *        parsed, laid out and drawn by elimgui (pure C, normal draw lists).
 *        See docs/diagrams.md for the supported subset.
 *
 * @status Diagram core, flowchart, xy chart, timeline, gantt.
 * @issues None
 * @todo None
 */
#ifndef ELI_DIAGRAM_ELI_DIAGRAM_H
#define ELI_DIAGRAM_ELI_DIAGRAM_H

#include "eli_diagram_types.h"
#include "eli_diagram_lex.h"
#include "eli_diagram_flowchart_parse.h"
#include "eli_diagram_flowchart_layout.h"
#include "eli_diagram_flowchart_draw.h"
#include "eli_diagram_xychart.h"
#include "eli_diagram_date.h"
#include "eli_diagram_timeline.h"
#include "eli_diagram_gantt_parse.h"
#include "eli_diagram_gantt_draw.h"
#include "eli_diagram_cache.h"
#include "eli_diagram_widget.h"

#endif /* ELI_DIAGRAM_ELI_DIAGRAM_H */
