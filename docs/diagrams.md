# Diagrams

`include/eli/diagram/` (`#include <eli/diagram/eli_diagram.h>`, or the umbrella header)

Mermaid-style text diagrams parsed, laid out and drawn by elimgui: pure C, no
JavaScript, no external renderer, drawn through the window draw list like any
widget. The syntax is a documented **subset** of mermaid's. Text outside it is
an error shown inline, never a guess and never a crash.

This document covers the widget, the cache, errors, flowcharts, xy charts,
timelines and gantt charts.

---

## Widget

```c
eli_diagram("##flow",
    "graph TD\n"
    "  A[Run submitted] --> B{Tagged?}\n"
    "  B -->|yes| C[Scheduler] --> D((Node))\n"
    "  B -- no --> E([Refused])\n",
    eli_make_vec2(0, 0));
```

| Function | Purpose |
|---|---|
| `bool eli_diagram(label, text, size)` | Draw NUL-terminated text; false on errors. |
| `bool eli_diagram_ex(label, text, text_len, size, flags)` | Same, with a length and flags. |
| `int eli_diagram_errors(label, out, max)` | Copy the errors; returns their count. |
| `bool eli_diagram_hovered_node(label, buf, size)` | Id of the flowchart node under the pointer. |

- `label` is the widget id and keys its cache entry. Call `eli_diagram_errors`
  / `eli_diagram_hovered_node` in the same window and id scope.
- `size`: a 0 component takes the diagram's own size, scaled down (never up) to
  fit the content width. `ELI_DIAGRAM_FIT` scales to the given size both ways.
- `ELI_DIAGRAM_NO_ERRORS_INLINE`: on errors draw nothing and take no space.
- The first keyword picks the type. Supported: `graph` / `flowchart`,
  `xychart-beta`, `timeline`, `gantt`. Lines
  starting with `%%` are comments. Statements end at a newline or `;`.

## Cache

Parsing and layout run only when the text changes. Each widget id has a cache
entry holding a copy of the text, the parsed model, its errors and its layout. A
frame with the same text (same bytes) only draws. A change of font or font size
lays out again without re-parsing. Entries not drawn for
`io.config_memory_compact_frames` frames (default 600; 0 = never) are freed on the
next diagram call; `eli_diagram_shutdown()` (widget shutdown hook) frees all.

All memory goes through `eli_mem`. A cache hit allocates nothing.

## Errors

Each error records a 1-based line, a 1-based byte column and a message, e.g.
`line 3, col 5: expected an edge (-->) or the end of the line`. Parsing goes on
after an error, statement by statement, keeping up to 64 errors. The inline box
shows the first five and how many more.

Limits (each past-limit case is an error; nothing is drawn):

| Limit | Value |
|---|---|
| Text | 65,536 bytes |
| Nodes | 512 |
| Edges | 2,048 |
| Label | 256 bytes |
| Nodes + bends in a layout | 8,192 |

The parser reads within bounds only and never recurses on the input; the
layout's DFS uses an explicit stack. The unit suite runs 20,000 random edits of
valid texts through parse and layout (also under ASan/UBSan).

---

## Flowchart

### Header

`graph <dir>` or `flowchart <dir>`; `<dir>` is `TD` / `TB` (top to bottom, the
default), `BT`, `LR` or `RL`.

### Nodes

| Syntax | Shape |
|---|---|
| `id` | rect labelled with its id |
| `id[text]` | rect |
| `id(text)` | rounded rect |
| `id{text}` | diamond |
| `id((text))` | circle |
| `id([text])` | stadium |
| `id[[text]]` | subroutine (rect with inner bars) |

`id` is `[A-Za-z0-9_]+`. Text may be `"quoted"` to contain brackets or `|`. A
node's first shape and text win; later uses of the id refer to it.

### Edges

| Syntax | Edge |
|---|---|
| `A --> B` | solid arrow (`--->`, `---->` too) |
| `A --- B` | solid line |
| `A -.-> B` / `A -.- B` | dotted arrow / line |
| `A ==> B` / `A === B` | thick arrow / line |
| `A <--> B` | arrows at both ends |
| `A -->\|text\| B` | labelled |
| `A -- text --> B`, `A -. text .-> B`, `A == text ==> B` | labelled |

Chains: `A --> B --> C`. Groups: `A & B --> C & D` adds every pair.

### Not supported (errors)

`subgraph` / `end`, `classDef`, `class`, `style`, `click`, `linkStyle`,
`direction`, other shapes (`[( )]`, `>text]`, `{{ }}`, ...; a `[(` reads as a
rect whose text starts with `(`), markdown or HTML in labels, multi-line labels.

### Layout

Layered and deterministic:

1. **Cycles.** A DFS from each node in definition order reverses edges that
   close a cycle; they are drawn in their written direction. Self-loops are a
   small loop on the node's right.
2. **Ranks.** Longest path from the sources.
3. **Bends.** An edge spanning several ranks gets a virtual node per rank in
   between, so it routes around the nodes.
4. **Order.** Each rank starts in definition order, then 8 alternating
   down / up sweeps sort it by the mean position of its neighbours (stable).
5. **Place.** Ranks are spaced 3 font heights apart, nodes 1.8 font heights
   apart, each rank centred. TD/BT stack ranks down/up, LR/RL right/left.
6. **Route.** Edges run through their bends, clipped to the node outlines
   (rect, circle, diamond), with a filled arrowhead per end and the label on a
   background box at the path's midpoint.

Node size is the text plus padding (font-relative), per shape.

### Colours

Nodes: `ELI_COL_FRAME_BG` fill (`ELI_COL_FRAME_BG_HOVERED` when hovered),
`ELI_COL_BORDER` outline, `ELI_COL_TEXT` text. Edges: `ELI_COL_TEXT_DISABLED`
(`ELI_COL_TEXT` for the hovered node's edges). Edge labels sit on
`ELI_COL_WINDOW_BG`. The error box uses `ELI_COL_FRAME_BG`, `ELI_COL_BORDER`,
`ELI_COL_TEXT`.

---

## xy chart

```
xychart-beta
  title "Final val_bpb by arm"
  x-axis [bl_b0, L1, "L2 deep", L3]
  y-axis "val_bpb" 2.4 --> 3.0
  bar [2.65, 2.61, 2.58, 2.63]
  line [2.66, 2.60, 2.62, 2.60]
```

Drawn by the [chart widgets](charts.md) (`eli_chart_bars`, `eli_chart_line`), so
it looks exactly like a hand-written chart with the same data (a unit test checks
the geometry is identical).

| Statement | Meaning |
|---|---|
| `xychart-beta [horizontal]` | Header; `horizontal` puts the categories on y (bars only). |
| `title "text"` or `title text` | A text line above the chart. |
| `x-axis [a, "b c", d]` | Category names (quoted to hold spaces or commas). |
| `x-axis "label" [a, b]` | Axis caption + categories. |
| `x-axis "label" lo --> hi` | Caption + numeric range: the points are labelled evenly from lo to hi. |
| `y-axis "label"` / `y-axis "label" lo --> hi` (or `[lo --> hi]`) | Caption, optional fixed range. |
| `bar [1, 2.5, -3, 4e2]` / `line [...]` | A series; any number of each, drawn in order. |

- Every series has one value per category; without an `x-axis` list, the first
  series sets the count and the points are labelled 1..n.
- Numbers: `[-+]digits[.digits][e[-+]digits]`, read with integer digits and an
  exact power of ten (identical on every platform).
- With two or more series the legend names them `bar 1`, `line 1`, ...
- Limits: 256 values per series, 32 series, 256 categories.
- Not supported (errors): line series in a horizontal chart, other keywords.

---

## Timeline

```
timeline
  title Assay rollout
  section Build
    12-03 : store : writer
    12-05 : mirror
  section Use
    12-08 : Research view : charts
          : picker
```

| Statement | Meaning |
|---|---|
| `timeline` | Header. |
| `title text` | A title line. |
| `section text` | Following periods belong to it (a coloured band, label above). |
| `period : event : event` | A period and its events (any text without `:`). |
| `: event` | More events for the period above. |

Periods are evenly spaced boxes on an axis (column width fits the widest text),
events stack under them. Sections take the chart series colours in order.
Limits: 128 periods, 512 events. Scales down to the content width like a flowchart.

## Gantt

```
gantt
  title Charts plan
  dateFormat YYYY-MM-DD
  section Charts
    Core + line    :done, p1, 2026-12-10, 1d
    Scatter + heat :active, p3, after p1, 2d
  section Diagrams
    Flowchart      :crit, p4, after p3, 3d
    Release        :milestone, after p4, 0d
```

| Statement | Meaning |
|---|---|
| `gantt` | Header. |
| `title text` | A title line. |
| `dateFormat YYYY-MM-DD` | The only date format (optional). |
| `section text` | Following tasks form a banded group labelled on the left. |
| `name : [tags,] [id,] [start,] end` | A task. |

- **Tags** (any order, first): `done` (dimmed), `active` (outlined), `crit`
  (alert colour), `milestone` (a diamond at the start).
- **Start**: a date, or `after id [id ...]` (the latest of their ends). Omitted:
  the previous task's end. The first task needs a start.
- **End**: a date (the bar ends where that day begins) or a duration `Nd` / `Nw`.
- With two items the first is an id when it is not a date or `after ...`.
- `after` may name tasks written later; starts resolve in passes. An unknown id,
  a cycle, a first task without a start, or an end before the start is an error
  on that task's line.
- Dates are day numbers from integer civil-calendar math (leap years checked;
  no time zones, no time of day).
- The chart fills the width; the date axis ticks every 1, 2, 7 or 14 days, or on
  the 1st of every 1, 2, 3, 6 or 12 months, keeping 70 px between labels. Task
  names sit inside their bar when they fit, else beside it (left of it at the
  right edge). Hover a row for its name, dates and length.
- Not supported (errors): `axisFormat`, `excludes`, `includes`, `todayMarker`,
  `tickInterval`, `weekday`, `click`, other date formats, times of day.
- Limit: 128 tasks.

## Tests

`tests/unit/test_diagram_timeline_gantt.c` (11 tests): date math (leap years,
month ends, a round trip over ±200,000 days), timeline parsing and errors, gantt
resolution (tags, chains, forward references, durations, previous starts) and
errors with line and column, goldens in `tests/goldens/diagram_timeline_gantt/`,
gantt hover, 0 allocations on a cache hit, and a 6,000-edit fuzz.

`tests/unit/test_diagram_xychart.c` (8 tests): every statement form and number
form, errors with line and column, the value limit, geometry identical to a
hand-written `eli_chart_*` chart, a golden in `tests/goldens/diagram_xychart/`,
0 allocations on a cache hit, and a 5,000-edit fuzz.

`tests/unit/test_diagram_flowchart.c` (19 tests): every syntax form, error lines
and columns, limits, layout ranks / bends / directions / ordering / no overlap /
edges ending on outlines, goldens in `tests/goldens/diagram_flowchart/` (TD, LR,
cycle with labels, shapes, error box), errors and hover through the API, the cache
(0 allocations on a hit, re-parse on change, compaction), and the fuzz.
`tests/probe/red_proof_diagram.sh` applies 21 mutations (10 flowchart, 5 xy chart,
6 timeline/gantt) that must each turn the suites red. `tests/probe/chart_snapshot.sh` renders diagrams to PNG as well.
