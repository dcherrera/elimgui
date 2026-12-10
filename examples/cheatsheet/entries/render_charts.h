/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file render_charts.h
 * @brief Live render functions for the cheatsheet's Charts category: line
 *        chart with a baseline and target, min-max band, delta to a reference,
 *        log axis, bars with error whiskers, horizontal bars, box and strip
 *        plots, scatter with labels, heatmaps. Data is literal (no <math.h>).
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

/* Per-arm results: final metric, seed min / max, and every seed. */
static const char *const k_cheat_arms[4] = { "baseline", "L1", "L2", "L3" };
static const double k_cheat_final[4] = { 2.65, 2.61, 2.58, 2.63 };
static const double k_cheat_min[4] = { 2.63, 2.58, 2.55, 2.59 };
static const double k_cheat_max[4] = { 2.67, 2.63, 2.60, 2.68 };
static const double k_cheat_seeds[24] = { 2.64, 2.65, 2.66, 2.63, 2.67, 2.65,
                                          2.60, 2.61, 2.62, 2.58, 2.63, 2.61,
                                          2.56, 2.57, 2.58, 2.55, 2.60, 2.70,
                                          2.62, 2.63, 2.59, 2.64, 2.68, 2.61 };
static const int k_cheat_counts[4] = { 6, 6, 6, 6 };

/** Final metric per arm with the seed range as error whiskers. */
static void cheat_render_chart_bars(void)
{
    if (eli_chart_begin("##cheat_bars", eli_make_vec2(0.0f, 200.0f), ELI_CHART_NONE)) {
        eli_chart_axes(NULL, "final val_bpb", ELI_CHART_AXIS_NONE, ELI_CHART_AXIS_NONE);
        eli_chart_set_categories(k_cheat_arms, 4);
        eli_chart_bars("mean, seed range", k_cheat_final, k_cheat_min, k_cheat_max, 4, NULL);
        eli_chart_end();
    }
}

/** The same bars along x, for long category names. */
static void cheat_render_chart_hbars(void)
{
    if (eli_chart_begin("##cheat_hbars", eli_make_vec2(0.0f, 200.0f), ELI_CHART_HORIZONTAL)) {
        eli_chart_axes("final val_bpb", NULL, ELI_CHART_AXIS_NONE, ELI_CHART_AXIS_NONE);
        eli_chart_set_categories(k_cheat_arms, 4);
        eli_chart_bars("mean", k_cheat_final, k_cheat_min, k_cheat_max, 4, NULL);
        eli_chart_end();
    }
}

/** Seed spread per arm: box (quartiles, median, whiskers) and strip side by side. */
static void cheat_render_chart_box(void)
{
    eli_chart_line_style strip = { ELI_CHART_SERIES_STRIP, 0, 0.0f };
    if (eli_chart_begin("##cheat_box", eli_make_vec2(0.0f, 200.0f), ELI_CHART_NONE)) {
        eli_chart_axes(NULL, "val_bpb", ELI_CHART_AXIS_NONE, ELI_CHART_AXIS_NONE);
        eli_chart_set_categories(k_cheat_arms, 4);
        eli_chart_box("box", k_cheat_seeds, k_cheat_counts, 4, NULL);
        eli_chart_box("strip", k_cheat_seeds, k_cheat_counts, 4, &strip);
        eli_chart_end();
    }
}

/** Speed against quality per quant, marker size by model size, labelled. */
static void cheat_render_chart_scatter(void)
{
    static const double s_tok[6] = { 12.0, 18.5, 21.0, 24.0, 9.5, 15.0 };
    static const double s_bpb[6] = { 2.61, 2.66, 2.70, 2.78, 2.58, 2.63 };
    static const float s_size[6] = { 8, 6, 6, 5, 12, 7 };
    static const char *const s_name[6] = { "Q8", "Q6", "Q5", "Q4", "BF16", "Q8+mtp" };
    if (eli_chart_begin("##cheat_scatter", eli_make_vec2(0.0f, 200.0f), ELI_CHART_NONE)) {
        eli_chart_axes("tok/s", "val_bpb", ELI_CHART_AXIS_NONE, ELI_CHART_AXIS_NONE);
        eli_chart_scatter_ex("quants", s_tok, s_bpb, s_size, s_name, 6, NULL);
        eli_chart_end();
    }
}

/** A learning-rate x batch sweep as ratios to the baseline, centred on 1.0. */
static void cheat_render_chart_heatmap(void)
{
    static const char *const s_lr[5] = { "1e-3", "2e-3", "4e-3", "8e-3", "16e-3" };
    static const char *const s_batch[4] = { "16", "32", "64", "128" };
    static const double s_grid[20] = { 1.02, 0.99, 0.97, 0.98, 1.04,
                                       1.00, 0.97, 0.95, 0.96, 1.03,
                                       0.99, 0.96, 0.94, 0.95, 1.01,
                                       1.01, 0.98, 0.96, 0.97, 1.06 };
    if (eli_chart_begin("##cheat_heat", eli_make_vec2(0.0f, 200.0f), ELI_CHART_NONE)) {
        eli_chart_axes("lr", "batch", ELI_CHART_AXIS_NONE, ELI_CHART_AXIS_NONE);
        eli_chart_heatmap("ratio", s_grid, 4, 5, s_batch, s_lr, ELI_CHART_MAP_DIVERGING, 1.0);
        eli_chart_end();
    }
}

#endif /* CHEAT_RENDER_CHARTS_H */
