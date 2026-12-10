/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file test_chart_line.c
 * @brief Chart core + line charts: golden draw-list traces (two lines with a
 *        baseline, band, log-y, delta ratio, NaN gap, hidden series), scale and
 *        tick values, decimation bounds, legend toggle, hover readout, the
 *        record limits, determinism, and zero allocations at steady state.
 *
 * Goldens: tests/goldens/chart_line/ (one .txt per golden) (ELI_UPDATE_GOLDENS=1 rewrites).
 *
 * @status Chart core and line charts.
 * @issues None
 * @todo None
 */
#include "eli_test.h"
#include "eli_test_trace.h"
#include "eli_test_ui.h"

#define SUITE "chart_line"

/* ---------------------------------------------------------------------------
 * Fixtures
 * --------------------------------------------------------------------------- */

static const double k_steps[10] = { 0, 100, 200, 300, 400, 500, 600, 700, 800, 900 };
static const double k_base[10] = { 3.20, 3.05, 2.94, 2.86, 2.80, 2.75, 2.71, 2.68, 2.66, 2.65 };
static const double k_arm[10] = { 3.18, 3.00, 2.88, 2.79, 2.73, 2.69, 2.66, 2.63, 2.61, 2.60 };
static const double k_lo[10] = { 3.15, 2.97, 2.85, 2.76, 2.70, 2.66, 2.63, 2.60, 2.58, 2.57 };
static const double k_hi[10] = { 3.22, 3.04, 2.92, 2.83, 2.77, 2.72, 2.69, 2.66, 2.64, 2.63 };
static const double k_log[6] = { 100.0, 20.0, 4.0, 0.8, 0.1, 0.012 };

/** What the current test draws inside its window. */
typedef enum {
    SCENE_LINES, SCENE_BAND, SCENE_LOG, SCENE_DELTA, SCENE_GAP, SCENE_DECIMATE, SCENE_NESTED,
    SCENE_MANY
} scene_kind;

static scene_kind g_scene = SCENE_LINES;
static eli_draw_list *g_dl = NULL;
static test_trace_mark g_mark;
static double g_big_x[5000], g_big_y[5000];

static void scene_series(void)
{
    eli_chart_line_style base = { ELI_CHART_SERIES_BASELINE, 0, 0.0f };
    switch (g_scene) {
    case SCENE_LINES:
        eli_chart_axes("step", "val_bpb", ELI_CHART_AXIS_NONE, ELI_CHART_AXIS_NONE);
        eli_chart_line("bl_b0", k_steps, k_base, 10, &base);
        eli_chart_line("L3", k_steps, k_arm, 10, NULL);
        eli_chart_hline(2.7, "target");
        break;
    case SCENE_BAND:
        eli_chart_axes("step", NULL, ELI_CHART_AXIS_NONE, ELI_CHART_AXIS_NONE);
        eli_chart_line_band("L3", k_steps, k_arm, k_lo, k_hi, 10, NULL);
        break;
    case SCENE_LOG:
        eli_chart_axes(NULL, "loss", ELI_CHART_AXIS_NONE, ELI_CHART_AXIS_LOG);
        eli_chart_line("loss", NULL, k_log, 6, &(eli_chart_line_style){ ELI_CHART_SERIES_MARKERS,
                                                                         0, 0.0f });
        break;
    case SCENE_DELTA:
        eli_chart_line_delta("L3 / bl_b0", k_steps, k_arm, 10, k_steps, k_base, 10,
                             ELI_CHART_DELTA_RATIO, NULL);
        eli_chart_hline(1.0, NULL);
        break;
    case SCENE_GAP: {
        static double gap[10];
        memcpy(gap, k_arm, sizeof(gap));
        gap[4] = NAN;
        gap[5] = INFINITY;
        eli_chart_line("gap", k_steps, gap, 10, &(eli_chart_line_style){ ELI_CHART_SERIES_DASHED,
                                                                          0, 0.0f });
        break;
    }
    case SCENE_DECIMATE:
        eli_chart_line("big", g_big_x, g_big_y, 5000, NULL);
        break;
    case SCENE_NESTED:
        eli_chart_line("a", k_steps, k_arm, 10, NULL);
        ELI_ASSERT_FALSE(eli_chart_begin("inner", eli_make_vec2(100, 100), 0));
        break;
    case SCENE_MANY:
        for (int i = 0; i < ELI_CHART_MAX_SERIES + 3; i++)
            eli_chart_line("s##many", k_steps, k_arm, 10, NULL);
        break;
    }
}

static void ui_chart(void)
{
    eli_set_next_window_pos(eli_make_vec2(0, 0), 0, eli_make_vec2(0, 0));
    eli_set_next_window_size(eli_make_vec2(440, 340), 0);
    eli_begin("Charts", NULL, ELI_WINDOW_NO_DECORATION | ELI_WINDOW_NO_MOVE |
                                  ELI_WINDOW_NO_SAVED_SETTINGS);
    g_dl = eli_get_window_draw_list();
    g_mark = test_trace_mark_now(g_dl);
    if (eli_chart_begin("##chart", eli_make_vec2(420, 300), ELI_CHART_NONE)) {
        scene_series();
        eli_chart_end();
    }
    eli_end();
}

/** Render one scene for two frames (the second is the one traced). */
static eli_context *render_scene(scene_kind scene)
{
    eli_context *ctx = test_ui_setup();
    g_scene = scene;
    eli_io_add_mouse_pos_event(-100.0f, -100.0f);
    test_ui_frames(ui_chart, 2);
    return ctx;
}

static void check_golden(scene_kind scene, const char *name)
{
    eli_context *ctx = render_scene(scene);
    ELI_ASSERT_TRUE(test_trace_check(g_dl, g_mark, SUITE, name));
    test_ui_teardown(ctx);
}

/* ---------------------------------------------------------------------------
 * Goldens
 * --------------------------------------------------------------------------- */

ELI_TEST(golden_lines_baseline_target) { check_golden(SCENE_LINES, "lines"); }
ELI_TEST(golden_band) { check_golden(SCENE_BAND, "band"); }
ELI_TEST(golden_log_y_markers) { check_golden(SCENE_LOG, "log_y"); }
ELI_TEST(golden_delta_ratio) { check_golden(SCENE_DELTA, "delta_ratio"); }
ELI_TEST(golden_nan_gap_dashed) { check_golden(SCENE_GAP, "nan_gap"); }

ELI_TEST(golden_hidden_series_after_legend_click) {
    eli_context *ctx = render_scene(SCENE_LINES);
    eli_chart_info info;
    ELI_ASSERT_TRUE(eli_chart_get_info(&info));
    /* Second legend row ("L3"): legend sits inside the plot's top-right corner. */
    float row_h = eli_get_text_line_height() + 2.0f;
    eli_vec2 p = eli_make_vec2(info.plot.x + info.plot.w - 20.0f,
                               info.plot.y + ELI_CHART_PAD * 1.5f + row_h * 1.5f);
    test_ui_click(ui_chart, p);
    eli_io_add_mouse_pos_event(-100.0f, -100.0f);
    test_ui_frame(ui_chart);
    ELI_ASSERT_TRUE(eli_chart_get_info(&info));
    ELI_ASSERT_FALSE(info.hidden[0]);
    ELI_ASSERT_TRUE(info.hidden[1]);
    ELI_ASSERT_EQ(info.drawn_points[1], 0);
    ELI_ASSERT_TRUE(test_trace_check(g_dl, g_mark, SUITE, "hidden_series"));
    test_ui_teardown(ctx);
}

/* ---------------------------------------------------------------------------
 * Scales and ticks
 * --------------------------------------------------------------------------- */

ELI_TEST(scale_floor_log10_is_exact_at_powers) {
    ELI_ASSERT_EQ(eli_chart_scale_floor_log10(1000.0), 3);
    ELI_ASSERT_EQ(eli_chart_scale_floor_log10(999.999), 2);
    ELI_ASSERT_EQ(eli_chart_scale_floor_log10(1e-3), -3);
    ELI_ASSERT_EQ(eli_chart_scale_floor_log10(1.0), 0);
    ELI_ASSERT_EQ(eli_chart_scale_floor_log10(0.0999), -2);
}

ELI_TEST(scale_linear_fit_and_ticks) {
    double lo = 0, hi = 0;
    eli_chart_scale_fit_linear(2.4, 3.2, false, &lo, &hi);
    ELI_ASSERT_FLT_NEAR(lo, 2.36, 1e-12);          /* 5% margin each side */
    ELI_ASSERT_FLT_NEAR(hi, 3.24, 1e-12);
    eli_chart_ticks t;
    eli_chart_scale_ticks_linear(lo, hi, 5, &t);
    ELI_ASSERT_EQ(t.count, 5);                     /* step 0.2 inside the margin */
    ELI_ASSERT_EQ(t.decimals, 1);
    ELI_ASSERT_FLT_NEAR(t.value[0], 2.4, 1e-12);
    ELI_ASSERT_FLT_NEAR(t.value[4], 3.2, 1e-12);
    eli_chart_scale_fit_linear(3.0, 7.0, true, &lo, &hi);
    ELI_ASSERT_FLT_NEAR(lo, 0.0, 0.0);             /* pinned at zero, no margin */
    ELI_ASSERT_FLT_NEAR(hi, 7.35, 1e-12);
    eli_chart_scale_fit_linear(5.0, 5.0, false, &lo, &hi);
    ELI_ASSERT_LT(lo, 5.0);
    ELI_ASSERT_GT(hi, 5.0);
}

ELI_TEST(scale_log_ticks_decades_and_minors) {
    eli_chart_ticks t;
    eli_chart_scale_ticks_log(1.0, 1000.0, 6, &t);
    int majors = 0, minors = 0;
    for (int i = 0; i < t.count; i++)
        t.major[i] ? majors++ : minors++;
    ELI_ASSERT_EQ(majors, 4);          /* 1, 10, 100, 1000 */
    ELI_ASSERT_EQ(minors, 24);         /* 2..9 in each of three decades */
    ELI_ASSERT_FLT_NEAR(t.value[0], 1.0, 0.0);
    ELI_ASSERT_FLT_NEAR(t.value[t.count - 1], 1000.0, 0.0);
    eli_chart_scale_ticks_log(1e-6, 1e6, 4, &t);
    majors = 0;
    for (int i = 0; i < t.count; i++)
        majors += t.major[i];
    ELI_ASSERT_LE(majors, 5);          /* 13 decades thinned to about 4 labels */
    eli_chart_scale_ticks_log(2.4, 3.2, 5, &t);
    ELI_ASSERT_GE(t.count, 3);         /* under a decade: linear ticks */
}

ELI_TEST(scale_tick_labels) {
    eli_chart_ticks t = { .decimals = 1 };
    char buf[32];
    eli_chart_scale_format_tick(2.5, &t, ELI_CHART_AXIS_NONE, buf, sizeof(buf));
    ELI_ASSERT_STR_EQ(buf, "2.5");
    eli_chart_scale_format_tick(1e5, &t, ELI_CHART_AXIS_LOG, buf, sizeof(buf));
    ELI_ASSERT_STR_EQ(buf, "1e5");
    eli_chart_scale_format_tick(1e-6, &t, ELI_CHART_AXIS_LOG, buf, sizeof(buf));
    ELI_ASSERT_STR_EQ(buf, "1e-6");
    eli_chart_scale_format_tick(12000.0, &t, ELI_CHART_AXIS_SI, buf, sizeof(buf));
    ELI_ASSERT_STR_EQ(buf, "12k");
    eli_chart_scale_format_tick(3.4e6, &t, ELI_CHART_AXIS_SI, buf, sizeof(buf));
    ELI_ASSERT_STR_EQ(buf, "3.4M");
}

ELI_TEST(chart_fits_x_to_data_and_y_with_margin) {
    eli_context *ctx = render_scene(SCENE_LINES);
    eli_chart_info info;
    ELI_ASSERT_TRUE(eli_chart_get_info(&info));
    ELI_ASSERT_FLT_NEAR(info.x_min, 0.0, 0.0);
    ELI_ASSERT_FLT_NEAR(info.x_max, 900.0, 0.0);
    ELI_ASSERT_FLT_NEAR(info.y_min, 2.57, 1e-9);  /* data 2.60..3.20, 5% margin */
    ELI_ASSERT_FLT_NEAR(info.y_max, 3.23, 1e-9);
    ELI_ASSERT_GE(info.y_ticks.count, 3);
    ELI_ASSERT_GT(info.plot.x, info.frame.x);
    ELI_ASSERT_LT(info.plot.y + info.plot.h, info.frame.y + info.frame.h);
    ELI_ASSERT_EQ(info.series_count, 2);
    test_ui_teardown(ctx);
}

ELI_TEST(chart_log_axis_skips_nonpositive) {
    static const double ys[4] = { 10.0, -1.0, 0.0, 1000.0 };
    double lo = 0, hi = 0;
    eli_chart_scale_fit_log(10.0, 1000.0, &lo, &hi);
    ELI_ASSERT_LT(lo, 10.0);
    ELI_ASSERT_GT(hi, 1000.0);
    eli_chart__series s = { .kind = ELI_CHART__LINE, .ys = ys, .count = 4 };
    g_eli_chart.y_flags = ELI_CHART_AXIS_LOG;
    g_eli_chart.info.y_min = lo;
    g_eli_chart.info.y_max = hi;
    g_eli_chart.plot = eli_make_rect(0, 0, 100, 100);
    ELI_ASSERT_TRUE(isfinite(eli_chart__y_px(eli_chart__sample_y(&s, 0))));
    ELI_ASSERT_FALSE(isfinite(eli_chart__y_px(eli_chart__sample_y(&s, 1))));
    ELI_ASSERT_FALSE(isfinite(eli_chart__y_px(eli_chart__sample_y(&s, 2))));
    g_eli_chart.y_flags = ELI_CHART_AXIS_NONE;
}

/* ---------------------------------------------------------------------------
 * Delta, decimation
 * --------------------------------------------------------------------------- */

ELI_TEST(delta_interpolates_reference_without_extrapolating) {
    static const double rx[2] = { 0.0, 10.0 }, ry[2] = { 1.0, 3.0 };
    static const double xs[3] = { 5.0, 10.0, 11.0 }, ys[3] = { 4.0, 6.0, 9.0 };
    eli_chart__series s = { .kind = ELI_CHART__DELTA, .xs = xs, .ys = ys, .count = 3,
                            .ref_xs = rx, .ref_ys = ry, .ref_count = 2,
                            .delta_mode = ELI_CHART_DELTA_DIFF };
    ELI_ASSERT_FLT_NEAR(eli_chart__sample_y(&s, 0), 2.0, 1e-12);
    ELI_ASSERT_FLT_NEAR(eli_chart__sample_y(&s, 1), 3.0, 1e-12);
    ELI_ASSERT_FALSE(isfinite(eli_chart__sample_y(&s, 2)));
    s.delta_mode = ELI_CHART_DELTA_RATIO;
    ELI_ASSERT_FLT_NEAR(eli_chart__sample_y(&s, 0), 2.0, 1e-12);
}

ELI_TEST(decimate_keeps_column_min_max_and_ends) {
    static eli_vec2 pts[1000], orig[1000];
    unsigned seed = 12345u;
    for (int i = 0; i < 1000; i++) {
        seed = seed * 1103515245u + 12345u;
        orig[i] = eli_make_vec2((float)i * 0.1f, (float)(seed >> 16) / 655.36f);
    }
    memcpy(pts, orig, sizeof(pts));
    int n = eli_chart_decimate_line(pts, 1000, 0.0f);
    ELI_ASSERT_LE(n, 2 * 100 + 2);
    ELI_ASSERT_FLT_NEAR(pts[0].x, orig[0].x, 0.0);
    ELI_ASSERT_FLT_NEAR(pts[n - 1].y, orig[999].y, 0.0);
    /* Every column keeps its true min and max, and at most 2 points plus the ends. */
    for (int col = 0; col < 100; col++) {
        float mn = FLT_MAX, mx = -FLT_MAX, kmn = FLT_MAX, kmx = -FLT_MAX;
        int kept = 0;
        for (int i = col * 10; i < col * 10 + 10; i++) {
            mn = eli_min_f(mn, orig[i].y);
            mx = eli_max_f(mx, orig[i].y);
        }
        for (int i = 0; i < n; i++) {
            if ((int)floorf(pts[i].x) != col)
                continue;
            kept++;
            kmn = eli_min_f(kmn, pts[i].y);
            kmx = eli_max_f(kmx, pts[i].y);
        }
        ELI_ASSERT_FLT_NEAR(kmn, mn, 0.0);
        ELI_ASSERT_FLT_NEAR(kmx, mx, 0.0);
        ELI_ASSERT_LE(kept, (col == 0 || col == 99) ? 3 : 2);
    }
}

ELI_TEST(decimate_band_one_step_per_column) {
    static eli_vec2 pts[2 * 400];
    for (int i = 0; i < 400; i++) {
        pts[2 * i] = eli_make_vec2((float)i * 0.25f, 50.0f - (float)(i % 7));
        pts[2 * i + 1] = eli_make_vec2((float)i * 0.25f, 60.0f + (float)(i % 5));
    }
    int steps = eli_chart_decimate_band(pts, 400, 0.0f);
    ELI_ASSERT_EQ(steps, 100);
    ELI_ASSERT_FLT_NEAR(pts[0].y, 47.0f, 0.0);   /* min top of column 0 (i = 0..3) */
    ELI_ASSERT_FLT_NEAR(pts[1].y, 63.0f, 0.0);   /* max bottom of column 0 */
}

ELI_TEST(chart_decimates_long_series) {
    for (int i = 0; i < 5000; i++) {
        g_big_x[i] = (double)i;
        g_big_y[i] = sin((double)i * 0.01) + 0.1 * sin((double)i * 1.7);
    }
    eli_context *ctx = render_scene(SCENE_DECIMATE);
    eli_chart_info info;
    ELI_ASSERT_TRUE(eli_chart_get_info(&info));
    ELI_ASSERT_GT(info.drawn_points[0], 100);
    ELI_ASSERT_LE(info.drawn_points[0], 2 * (int)info.plot.w + 2);
    test_ui_teardown(ctx);
}

/* ---------------------------------------------------------------------------
 * Hover, limits, determinism, memory
 * --------------------------------------------------------------------------- */

ELI_TEST(hover_reads_nearest_sample_per_series) {
    eli_context *ctx = render_scene(SCENE_LINES);
    eli_chart_info info;
    ELI_ASSERT_TRUE(eli_chart_get_info(&info));
    float x3 = info.plot.x + info.plot.w * 0.3f + 2.0f;   /* step 300 of 0..1000 */
    eli_io_add_mouse_pos_event(x3, info.plot.y + info.plot.h * 0.8f);
    test_ui_frame(ui_chart);
    eli_chart_hover h;
    ELI_ASSERT_TRUE(eli_chart_get_hover(&h));
    ELI_ASSERT_EQ(h.count, 2);
    ELI_ASSERT_EQ(h.items[0].index, 3);
    ELI_ASSERT_FLT_NEAR(h.x, 300.0, 0.0);
    ELI_ASSERT_FLT_NEAR(h.items[1].y, k_arm[3], 0.0);
    ELI_ASSERT_STR_EQ(h.items[1].label, "L3");
    eli_io_add_mouse_pos_event(-100.0f, -100.0f);
    test_ui_frame(ui_chart);
    ELI_ASSERT_FALSE(eli_chart_get_hover(&h));
    test_ui_teardown(ctx);
}

ELI_TEST(hover_band_reports_bounds) {
    eli_context *ctx = render_scene(SCENE_BAND);
    eli_chart_info info;
    ELI_ASSERT_TRUE(eli_chart_get_info(&info));
    eli_io_add_mouse_pos_event(info.plot.x + 1.0f, info.plot.y + 10.0f);
    test_ui_frame(ui_chart);
    eli_chart_hover h;
    ELI_ASSERT_TRUE(eli_chart_get_hover(&h));
    ELI_ASSERT_TRUE(h.items[0].has_band);
    ELI_ASSERT_FLT_NEAR(h.items[0].lo, k_lo[0], 0.0);
    ELI_ASSERT_FLT_NEAR(h.items[0].hi, k_hi[0], 0.0);
    test_ui_teardown(ctx);
}

ELI_TEST(nested_begin_is_refused) {
    eli_context *ctx = render_scene(SCENE_NESTED);
    eli_chart_info info;
    ELI_ASSERT_TRUE(eli_chart_get_info(&info));
    ELI_ASSERT_EQ(info.series_count, 1);
    test_ui_teardown(ctx);
}

ELI_TEST(series_past_the_pool_are_counted) {
    eli_context *ctx = render_scene(SCENE_MANY);
    eli_chart_info info;
    ELI_ASSERT_TRUE(eli_chart_get_info(&info));
    ELI_ASSERT_EQ(info.series_count, ELI_CHART_MAX_SERIES);
    ELI_ASSERT_EQ(info.dropped_series, 3);
    test_ui_teardown(ctx);
}

ELI_TEST(same_inputs_same_geometry) {
    eli_context *ctx = render_scene(SCENE_BAND);
    test_trace_buf a = test_trace_capture(g_dl, g_mark);
    test_ui_frame(ui_chart);
    test_trace_buf b = test_trace_capture(g_dl, g_mark);
    ELI_ASSERT_TRUE(a.len > 0 && a.len == b.len && memcmp(a.data, b.data, a.len) == 0);
    free(a.data);
    free(b.data);
    test_ui_teardown(ctx);
}

static long g_calls = 0;

static void *count_alloc(size_t sz, void *user)
{
    (void)user;
    g_calls++;
    return malloc(sz);
}

static void count_free(void *p, void *user)
{
    (void)user;
    free(p);
}

ELI_TEST(steady_state_frames_allocate_nothing) {
    for (int i = 0; i < 5000; i++) {
        g_big_x[i] = (double)i;
        g_big_y[i] = (double)(i % 97);
    }
    eli_set_allocator_functions(count_alloc, count_free, NULL);
    eli_context *ctx = test_ui_setup();
    static const scene_kind scenes[] = { SCENE_LINES, SCENE_BAND, SCENE_LOG, SCENE_DELTA,
                                         SCENE_GAP, SCENE_DECIMATE };
    for (int k = 0; k < (int)(sizeof(scenes) / sizeof(scenes[0])); k++) {
        g_scene = scenes[k];
        eli_io_add_mouse_pos_event(150.0f, 150.0f);   /* hover + tooltip on */
        test_ui_frames(ui_chart, 100);
        long before = g_calls;
        test_ui_frames(ui_chart, 100);
        ELI_ASSERT_EQ(g_calls - before, 0);
    }
    test_ui_teardown(ctx);
    eli_set_allocator_functions(NULL, NULL, NULL);
}

ELI_TEST_MAIN()
