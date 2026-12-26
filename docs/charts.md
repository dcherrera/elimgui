# Charts

`include/eli/chart/` (`#include <eli/chart/eli_chart.h>`, or the umbrella header)

Charts with axes, nice ticks, a legend and a hover tooltip, for data that needs
more than `eli_plot_lines` (see [Plotting](plotting.md), which stays the Dear
ImGui sparkline API). This document covers the chart core, line charts (plain
lines, min-max bands, deltas to a reference, reference lines, log axes), bar
charts with error whiskers, box / strip plots, scatter plots and heatmaps.

---

## Model

```c
eli_chart_line_style base = { ELI_CHART_SERIES_BASELINE, 0, 0.0f };
if (eli_chart_begin("##loss", eli_make_vec2(0, 240), ELI_CHART_NONE)) {
    eli_chart_axes("step", "val_bpb", ELI_CHART_AXIS_NONE, ELI_CHART_AXIS_LOG);
    eli_chart_line("baseline", steps, base_y, n, &base);
    eli_chart_line_band("lever", steps, mean, lo, hi, n, NULL);
    eli_chart_hline(2.5, "target");
    eli_chart_end();
}
```

- `eli_chart_begin` reserves the item at the cursor and returns false when it is
  clipped, the window skips items, or a chart is already open (no nesting). Only
  call `eli_chart_end` when it returned true.
- Series calls **record** a descriptor. They copy no samples: the arrays (and a
  getter's `data`) must stay valid until `eli_chart_end`.
- `eli_chart_end` fits the domains over every visible series, lays out the axes,
  and draws. The first frame is already fitted (no one-frame lag), and the output
  is a function of the inputs, the legend's hidden bits and the mouse only.
- Values are `double`. Non-finite samples (NaN, ±inf) are gaps.
- Samples should be in increasing x.

### Sizing and layout

`size` follows `eli_calc_item_size`: a 0 component takes the item width or 12
text lines. Inside the item, the plot rect leaves room for the y tick labels
(left), the x tick labels and caption (bottom), the y caption (top) and, with
`ELI_CHART_LEGEND_OUTSIDE`, the legend (right).

---

## API

| Function | Purpose |
|---|---|
| `bool eli_chart_begin(label, size, flags)` | Open a chart at the cursor. |
| `void eli_chart_end(void)` | Fit, lay out, draw; update hover and legend. |
| `void eli_chart_axes(x_label, y_label, x_flags, y_flags)` | Captions (NULL/"" = none) and axis flags. |
| `void eli_chart_set_x_domain(lo, hi)` / `eli_chart_set_y_domain(lo, hi)` | Fix a domain instead of fitting it. |
| `void eli_chart_line(label, xs, ys, count, style)` | Line; `xs` NULL = 0..count-1. |
| `void eli_chart_line_fn(label, xs, getter, data, count, style)` | Line with y from `getter(data, i)`. |
| `void eli_chart_line_band(label, xs, mean, lo, hi, count, style)` | lo..hi band, then the mean line (`mean` may be NULL). |
| `void eli_chart_line_delta(label, xs, ys, count, ref_xs, ref_ys, ref_count, mode, style)` | `y - ref(x)` or `y / ref(x)`. |
| `void eli_chart_hline(y, label)` / `eli_chart_vline(x, label)` | Dashed reference line, optional label. |
| `void eli_chart_set_categories(names, count)` | Name the bar / box categories. |
| `void eli_chart_bars(label, values, err_lo, err_hi, count, style)` | One bar per category, optional error whisker. |
| `void eli_chart_bars_colored(label, values, err_lo, err_hi, colors, count, style)` | As `eli_chart_bars`, each bar filled in `colors[i]` (alpha 0 = the series colour). |
| `void eli_chart_box(label, samples, counts, groups, style)` | Box (or strip) per category. |
| `void eli_chart_scatter(label, xs, ys, count, style)` | A marker per point. |
| `void eli_chart_scatter_ex(label, xs, ys, sizes, point_labels, count, style)` | Per-point size (px) and text. |
| `void eli_chart_heatmap(label, values, rows, cols, row_names, col_names, map, center)` | Coloured grid with a colour bar. |
| `eli_col32 eli_chart_colormap_sample(map, t)` | A colour map's colour at t in [0, 1]. |
| `bool eli_chart_get_info(eli_chart_info *out)` | Plot rect, domains, ticks, points drawn per series, hidden bits. |
| `bool eli_chart_get_hover(eli_chart_hover *out)` | Per series, the sample nearest the pointer's x. |

`label` is the legend text; `##` hides the rest of it, and the whole label keys
the series' legend toggle.

### Flags

| `eli_chart_flags` | |
|---|---|
| `ELI_CHART_NO_LEGEND` | No legend. |
| `ELI_CHART_NO_TOOLTIP` | Hover highlight only. |
| `ELI_CHART_NO_GRID` | No grid lines. |
| `ELI_CHART_NO_FRAME` | No plot background. |
| `ELI_CHART_LEGEND_OUTSIDE` | Legend right of the plot instead of inside its top-right corner. |
| `ELI_CHART_HORIZONTAL` | Bars and boxes: categories on the y axis, values along x. |

| `eli_chart_axis_flags` | |
|---|---|
| `ELI_CHART_AXIS_LOG` | Base-10 log scale; non-positive values are skipped. |
| `ELI_CHART_AXIS_INVERT` | High values left / at the bottom. |
| `ELI_CHART_AXIS_NO_TICKS` | No tick labels or grid on this axis. |
| `ELI_CHART_AXIS_INCLUDE_ZERO` | The fitted domain reaches 0 (linear). |
| `ELI_CHART_AXIS_SI` | Labels >= 10^4 as `12k`, `3.4M`, `1G`. |

| `eli_chart_series_flags` (in `eli_chart_line_style.flags`) | |
|---|---|
| `ELI_CHART_SERIES_BASELINE` | Neutral ink (`ELI_COL_CHART_BASELINE`), 2 px. Takes no palette slot. |
| `ELI_CHART_SERIES_DASHED` | Dashed stroke. |
| `ELI_CHART_SERIES_MARKERS` | A 4 px square on every drawn point. |
| `ELI_CHART_SERIES_NO_LEGEND` | Not listed in the legend. |
| `ELI_CHART_SERIES_STRIP` | `eli_chart_box`: every sample as a point instead of a box. |

`eli_chart_line_style` is `{ flags, color, thickness }`; pass NULL, or 0 for
`color` / `thickness`, for the defaults (palette colour in series order, 1.5 px).

---

## Scales and ticks

- **Fitting.** The value axis (y, or x in a horizontal chart) is the data range
  plus a 5% margin on each side, so data never touches the edge; with
  `INCLUDE_ZERO`, or for bars, it reaches 0 and that side gets no margin. x of a
  line chart keeps the data range exactly. A degenerate range widens by ±0.5.
  Ticks are the "nice" values (1, 2, 5 × 10^k) inside the domain, about one per
  40 px on y and 80 px on x.
- **Log.** The domain is the data range padded by 2% of its log span. Under one
  decade the ticks are linear nice values; up to two decades 1, 2 and 5 × 10^k;
  beyond, whole decades thinned to about the target count. Minor grid lines at
  1..9 × 10^k up to three decades. Decade ticks use whole exponents and an exact
  power-of-ten table, never a log/pow round trip.
- **Labels.** Linear labels use the decimals of the tick step (`2.4`, `2.6`); log
  labels outside 1e-3..1e4 print as `1e5`.

## Bands, deltas, reference lines

- A band step is valid when lo and hi are finite and lo <= hi (and positive on a
  log axis). Consecutive valid steps are joined by a filled quad in the series
  colour at alpha `ELI_CHART_FILL_ALPHA` (0.22); the mean line is drawn on top.
- A delta interpolates the reference linearly over its x (`ref_xs` increasing).
  Outside the reference range, or where `ref(x)` is 0 for a ratio, it has a gap.
- Reference lines are dashed in `ELI_COL_TEXT_DISABLED` and count toward the
  fitted domain. At most `ELI_CHART_MAX_REFS` (16) per chart.

## Bars and boxes

- **Categories.** Category *i* sits at axis position *i*; the category axis spans
  [-0.5, count - 0.5] and is labelled with the names (thinned when they would
  overlap) instead of numeric ticks. Without `eli_chart_set_categories` the count
  is the longest bar / box series and the labels are 0, 1, 2, ... At most
  `ELI_CHART_MAX_CATEGORIES` (256).
- **Groups.** Bar and box series share each category side by side, in record
  order, inside 80% of its width.
- **Bars.** Filled in the series colour (or, with `eli_chart_bars_colored`, the bar's
  own colour; the legend swatch and the hover keep the series colour) from 0 (linear)
  or the axis bottom (log).
  `err_lo` / `err_hi` (both or neither) are absolute bounds drawn as a whisker
  with caps in `ELI_COL_TEXT`. Non-finite values draw nothing.
- **Boxes.** `samples` holds each category's samples back to back (`counts[i]`
  for category *i*); non-finite samples are ignored. The box spans Q1..Q3 (fill
  at `ELI_CHART_FILL_ALPHA`, outline in the series colour), the median is a 2 px
  line, whiskers reach the most extreme samples within 1.5 IQR, and the rest are
  points. Quartiles are type 7 (linear between order statistics, as R and NumPy
  default), computed on a heapsorted copy in the value scratch each frame.
- **Strip** (`ELI_CHART_SERIES_STRIP`). Every sample is a 3 px point, spread
  across the slot by a hash of (series, index), so the spread never changes.

## Scatter

- A square marker per point (5 px, or `sizes[i]` clamped to 2..40 px) in the
  series colour. Points with a non-finite coordinate are skipped. Both axes get
  the 5% margin in a chart with scatter series.
- More than `ELI_CHART_SCATTER_DEDUPE` (1024) equal-size points keep the first
  point of each 5 px cell (a bitset in the point scratch), so a dense cloud
  draws at most one marker per cell.
- `point_labels` (first 64 points) are drawn right of the marker, or left at the
  plot's right edge; a label that would overlap an earlier one is skipped.
- Hover picks the nearest point within `ELI_CHART_SCATTER_HOVER` (8 px).

## Heatmap

- `values[r * cols + c]` is row *r* (from the top), column *c*. Names label rows
  (left) and columns (bottom), thinned when they would overlap; NULL = indices.
  One heatmap per chart: the first visible one sets both axes. It takes no legend
  row or palette slot.
- Colours: `ELI_CHART_MAP_SEQUENTIAL` (9 viridis stops, data min to max) or
  `ELI_CHART_MAP_DIVERGING` (9 blue–white–red stops, symmetric around `center`:
  0 for differences, 1 for ratios). Interpolation is integer per channel, so
  colours are identical on every platform.
- A cell at least 28 × 14 px shows its value (`%.3g`) in black or white,
  whichever reads on it. A non-finite cell is drawn in `ELI_COL_FRAME_BG` with a
  diagonal stroke.
- Grids finer than the plot, or with more than `ELI_CHART_HEATMAP_MAX_CELLS`
  (8,192) cells, merge into blocks showing their most extreme value (largest, or
  furthest from the centre); hover still reads the exact cell.
- A colour bar right of the plot shows the map with 3–5 ticks.
- Hover outlines the cell; the tooltip shows `row / column` and the value
  (`hover.row`, `hover.col`).

## Legend, hover, tooltip

- The legend lists every series not flagged `NO_LEGEND`. Inside the plot it takes
  the corner (top-right, top-left, bottom-right, bottom-left, in that order) that
  covers the fewest drawn points (bars by area); `eli_chart_info.legend` is its
  rect. Clicking a row hides or
  shows that series from the next frame: the bit lives in the context's state
  storage (`eli_set_state_storage`) or, when the app set none, in a chart
  fallback storage. Nothing is saved to disk. Hidden series are left out of the
  fitted domain and the hover.
- With the pointer over the plot, each visible line series reports the sample
  whose x is nearest the pointer (crosshair and a mark per series); bars and boxes
  report the category under the pointer (`hover.category`; the category is
  shaded). Unless `NO_TOOLTIP`, a tooltip window shows `x` or the category name,
  then one line per series in its colour: `label value`, `[lo, hi]` for a band or
  error bounds, `median [q1, q3] n=N` for a box. `eli_chart_get_hover` returns the
  same data.
- The chart is one item (`eli_button_behavior`), so clicking it does not move the
  window.

## Decimation and limits

- A run of more than `2 × plot width + 2` points keeps, per pixel column, the
  points with the column's min and max y (plus the run's first and last point).
  The drawn shape is exact at that resolution. A long band keeps one step per
  column spanning the column's extent.
- `ELI_CHART_MAX_SERIES` (32, overridable) series per chart; more are ignored and
  counted in `eli_chart_info.dropped_series`.

## Colours

| Slot | Use |
|---|---|
| `ELI_COL_CHART_SERIES_0..7` | Series colours in record order (the Okabe-Ito colour-blind-safe set; adjusted per theme). |
| `ELI_COL_CHART_BASELINE` | Baseline series. |
| `ELI_COL_CHART_GRID` | Grid (minor lines at half alpha). |
| `ELI_COL_FRAME_BG` | Plot background. |
| `ELI_COL_BORDER` | Plot border. |
| `ELI_COL_TEXT_DISABLED` | Tick labels, reference lines, crosshair. |
| `ELI_COL_TEXT` | Captions, legend text. |
| `ELI_COL_WINDOW_BG` | Legend background (85% alpha). |

## Memory

Series descriptors live in a fixed pool (no heap). A point scratch buffer and a
value scratch buffer (box statistics) grow through `eli_mem_realloc` to the
largest series drawn and are reused every frame; they and the fallback legend
storage are freed by `eli_chart_shutdown()` from the widget shutdown hook.
Steady-state frames allocate nothing.

## Geometry

Non-AA and deterministic, like every elimgui primitive: plot background (4 vtx),
one line per grid tick, glyph quads per label, one polyline per finite run
(2 vertices per point), one quad per band step, a dashed path per reference line,
a rect per legend swatch, a rect per bar plus three lines per error whisker, per
box a fill, an outline, the median line, two whiskers and a rect per outlier, a
rect per scatter marker, and a rect per heatmap cell (plus its text) and eight
gradient rects for the colour bar.

## Tests

`tests/unit/test_chart_line.c`, `test_chart_bars.c` and `test_chart_scatter_heatmap.c`:
golden draw-list traces in `tests/goldens/chart_*/` (see [Testing](testing.md#golden-traces)),
tick and domain values, decimation bounds, quartiles against hand values, colour
map stops, legend toggle and corner, hover (samples, categories, points, cells),
cloud thinning and grid merging, limits, determinism, and zero allocations over
100 steady frames per scene. `tests/probe/red_proof_charts.sh` applies 24
mutations that must each turn the suites red. `tests/probe/chart_snapshot.sh` renders a
gallery to PNG (software rasteriser, no window) for looking at the output.
