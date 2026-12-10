/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file rows_charts.h
 * @brief Cheatsheet rows for the Charts category. Fragment, no include guard:
 *        include inside a cheat_entry array initializer. Field order:
 *        { category, title, api, description, snippet, render }; every entry is
 *        comma-terminated.
 *
 * @status Cheatsheet content (charts). Not library API.
 * @issues None
 * @todo None
 */

{ "Charts", "Line Chart",
  "bool eli_chart_begin(label, size, flags) / void eli_chart_end(void)\n"
  "eli_chart_axes(x_label, y_label, x_flags, y_flags)\n"
  "eli_chart_line(label, xs, ys, count, style) / eli_chart_hline(y, label)",
  "Axes, nice ticks, legend and hover tooltip. Series are recorded between "
  "begin and end and drawn by end, so the first frame is already fitted. "
  "Click a legend row to hide a series.",
  "eli_chart_line_style base = { ELI_CHART_SERIES_BASELINE, 0, 0.0f };\n"
  "if (eli_chart_begin(\"##loss\", eli_make_vec2(0, 200), ELI_CHART_NONE)) {\n"
  "    eli_chart_axes(\"step\", \"val_bpb\", ELI_CHART_AXIS_NONE, ELI_CHART_AXIS_NONE);\n"
  "    eli_chart_line(\"baseline\", steps, base, 10, &base);\n"
  "    eli_chart_line(\"lever\", steps, arm, 10, NULL);\n"
  "    eli_chart_hline(2.7, \"target\");\n"
  "    eli_chart_end();\n"
  "}",
  cheat_render_chart_line },

{ "Charts", "Band (min-max)",
  "void eli_chart_line_band(label, xs, mean, lo, hi, count, style)",
  "A translucent lo..hi band (e.g. the seed spread) with the mean line on top. "
  "The tooltip shows mean [lo, hi].",
  "eli_chart_line_band(\"lever (6 seeds)\", steps, mean, lo, hi, 10, NULL);",
  cheat_render_chart_band },

{ "Charts", "Delta to Reference",
  "void eli_chart_line_delta(label, xs, ys, count, ref_xs, ref_ys, ref_count,\n"
  "                          mode, style)",
  "Plots y - ref(x) (ELI_CHART_DELTA_DIFF) or y / ref(x) (ELI_CHART_DELTA_RATIO), "
  "with the reference interpolated at each x. Pair with eli_chart_hline(0 or 1).",
  "eli_chart_line_delta(\"ratio\", steps, arm, 10, steps, base, 10,\n"
  "                     ELI_CHART_DELTA_RATIO, NULL);\n"
  "eli_chart_hline(1.0, NULL);",
  cheat_render_chart_delta },

{ "Charts", "Log Axis",
  "eli_chart_axes(x_label, y_label, x_flags, ELI_CHART_AXIS_LOG)",
  "Base-10 log scale: decade ticks (1, 2, 5 under two decades), minor grid, "
  "non-positive values skipped. ELI_CHART_SERIES_MARKERS marks each point.",
  "eli_chart_line_style markers = { ELI_CHART_SERIES_MARKERS, 0, 0.0f };\n"
  "eli_chart_axes(\"epoch\", \"loss\", ELI_CHART_AXIS_NONE, ELI_CHART_AXIS_LOG);\n"
  "eli_chart_line(\"loss\", NULL, loss, 8, &markers);",
  cheat_render_chart_log },

{ "Charts", "Bars with Error Bars",
  "void eli_chart_set_categories(names, count)\n"
  "void eli_chart_bars(label, values, err_lo, err_hi, count, style)",
  "One bar per category; err_lo / err_hi are absolute bounds drawn as a whisker "
  "(e.g. the seed min and max). Several bar series group side by side. Bars start "
  "at 0; hover a category for its values.",
  "eli_chart_set_categories(arms, 4);\n"
  "eli_chart_bars(\"mean, seed range\", final, seed_min, seed_max, 4, NULL);",
  cheat_render_chart_bars },

{ "Charts", "Horizontal Bars",
  "bool eli_chart_begin(label, size, ELI_CHART_HORIZONTAL)",
  "Categories on the y axis and values along x: room for long names.",
  "if (eli_chart_begin(\"##arms\", eli_make_vec2(0, 200), ELI_CHART_HORIZONTAL)) {\n"
  "    eli_chart_set_categories(arms, 4);\n"
  "    eli_chart_bars(\"mean\", final, seed_min, seed_max, 4, NULL);\n"
  "    eli_chart_end();\n"
  "}",
  cheat_render_chart_hbars },

{ "Charts", "Box and Strip",
  "void eli_chart_box(label, samples, counts, groups, style)",
  "Per category: box from Q1 to Q3, median, whiskers to the last sample within "
  "1.5 IQR, outliers as points. ELI_CHART_SERIES_STRIP draws every sample instead "
  "(spread by a fixed hash, so it never moves).",
  "eli_chart_line_style strip = { ELI_CHART_SERIES_STRIP, 0, 0.0f };\n"
  "eli_chart_set_categories(arms, 4);\n"
  "eli_chart_box(\"box\", seeds, counts, 4, NULL);      /* counts[i] seeds per arm */\n"
  "eli_chart_box(\"strip\", seeds, counts, 4, &strip);",
  cheat_render_chart_box },

{ "Charts", "Scatter",
  "void eli_chart_scatter(label, xs, ys, count, style)\n"
  "void eli_chart_scatter_ex(label, xs, ys, sizes, point_labels, count, style)",
  "A square marker per point, for trade-offs. _ex adds a size (px) and a text "
  "label per point; labels that would overlap are skipped. Hover within 8 px.",
  "eli_chart_scatter_ex(\"quants\", tok_s, bpb, sizes, names, 6, NULL);",
  cheat_render_chart_scatter },

{ "Charts", "Heatmap",
  "void eli_chart_heatmap(label, values, rows, cols, row_names, col_names,\n"
  "                       map, center)",
  "A rows x cols grid (row 0 on top) coloured by ELI_CHART_MAP_SEQUENTIAL or "
  "ELI_CHART_MAP_DIVERGING (symmetric around center), with a colour bar, the "
  "value in roomy cells, and the cell under the pointer in the tooltip.",
  "eli_chart_heatmap(\"ratio\", grid, 4, 5, batches, lrs,\n"
  "                  ELI_CHART_MAP_DIVERGING, 1.0);",
  cheat_render_chart_heatmap },
