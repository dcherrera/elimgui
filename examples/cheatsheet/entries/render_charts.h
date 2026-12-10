/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file render_charts.h
 * @brief Live render functions for the cheatsheet's Charts category: line
 *        chart with a baseline and target, min-max band, delta to a reference,
 *        log axis. Data is literal (no <math.h>).
 *
 * @status Cheatsheet content (charts). Not library API.
 * @issues None
 * @todo None
 */
#ifndef CHEAT_RENDER_CHARTS_H
#define CHEAT_RENDER_CHARTS_H

#include <eli/elimgui.h>

/* Shared sample data: a loss-like curve per arm over 10 steps. */
static const double k_cheat_steps[10] = { 0, 100, 200, 300, 400, 500, 600, 700, 800, 900 };
static const double k_cheat_base[10] = { 3.20, 3.05, 2.94, 2.86, 2.80, 2.75, 2.71, 2.68, 2.66,
                                         2.65 };
static const double k_cheat_arm[10] = { 3.18, 3.00, 2.88, 2.79, 2.73, 2.69, 2.66, 2.63, 2.61,
                                        2.60 };
static const double k_cheat_lo[10] = { 3.15, 2.97, 2.85, 2.76, 2.70, 2.66, 2.63, 2.60, 2.58,
                                       2.57 };
static const double k_cheat_hi[10] = { 3.22, 3.04, 2.92, 2.83, 2.77, 2.72, 2.69, 2.66, 2.64,
                                       2.63 };

/** Two arms, the baseline in neutral ink, and a dashed target line. */
static void cheat_render_chart_line(void)
{
    eli_chart_line_style base = { ELI_CHART_SERIES_BASELINE, 0, 0.0f };
    if (eli_chart_begin("##cheat_line", eli_make_vec2(0.0f, 200.0f), ELI_CHART_NONE)) {
        eli_chart_axes("step", "val_bpb", ELI_CHART_AXIS_NONE, ELI_CHART_AXIS_NONE);
        eli_chart_line("baseline", k_cheat_steps, k_cheat_base, 10, &base);
        eli_chart_line("lever", k_cheat_steps, k_cheat_arm, 10, NULL);
        eli_chart_hline(2.7, "target");
        eli_chart_end();
    }
}

/** A mean line with its seed min-max band. */
static void cheat_render_chart_band(void)
{
    if (eli_chart_begin("##cheat_band", eli_make_vec2(0.0f, 200.0f), ELI_CHART_NONE)) {
        eli_chart_axes("step", NULL, ELI_CHART_AXIS_NONE, ELI_CHART_AXIS_NONE);
        eli_chart_line_band("lever (6 seeds)", k_cheat_steps, k_cheat_arm, k_cheat_lo,
                            k_cheat_hi, 10, NULL);
        eli_chart_end();
    }
}

/** The lever divided by the baseline at each step, against the 1.0 line. */
static void cheat_render_chart_delta(void)
{
    if (eli_chart_begin("##cheat_delta", eli_make_vec2(0.0f, 200.0f), ELI_CHART_NONE)) {
        eli_chart_axes("step", "lever / baseline", ELI_CHART_AXIS_NONE, ELI_CHART_AXIS_NONE);
        eli_chart_line_delta("ratio", k_cheat_steps, k_cheat_arm, 10, k_cheat_steps,
                             k_cheat_base, 10, ELI_CHART_DELTA_RATIO, NULL);
        eli_chart_hline(1.0, NULL);
        eli_chart_end();
    }
}

/** Five decades on a log y axis, with markers. */
static void cheat_render_chart_log(void)
{
    static const double s_loss[8] = { 120.0, 31.0, 8.2, 2.1, 0.55, 0.14, 0.036, 0.009 };
    eli_chart_line_style markers = { ELI_CHART_SERIES_MARKERS, 0, 0.0f };
    if (eli_chart_begin("##cheat_log", eli_make_vec2(0.0f, 200.0f), ELI_CHART_NONE)) {
        eli_chart_axes("epoch", "loss", ELI_CHART_AXIS_NONE, ELI_CHART_AXIS_LOG);
        eli_chart_line("loss", NULL, s_loss, 8, &markers);
        eli_chart_end();
    }
}

#endif /* CHEAT_RENDER_CHARTS_H */
