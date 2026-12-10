/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file test_chart_scatter_heatmap.c
 * @brief Scatter and heatmap charts: goldens (scatter, sized + labelled
 *        scatter, sequential heatmap, diverging heatmap with a NaN cell),
 *        colour-map stops, point and cell hover, scatter cell thinning, heatmap
 *        block merging, legend corner choice, and zero allocations at steady
 *        state.
 *
 * Goldens: tests/goldens/chart_scatter_heatmap/ (ELI_UPDATE_GOLDENS=1 rewrites).
 *
 * @status Chart scatter and heatmap.
 * @issues None
 * @todo None
 */
#include "eli_test.h"
#include "eli_test_trace.h"
#include "eli_test_ui.h"

#define SUITE "chart_scatter_heatmap"

static const double k_tok[6] = { 12.0, 18.5, 21.0, 24.0, 9.5, 15.0 };
static const double k_bpb[6] = { 2.61, 2.66, 2.70, 2.78, 2.58, 2.63 };
static const float k_sizes[6] = { 8, 6, 6, 5, 12, 7 };
static const char *const k_names[6] = { "Q8", "Q6", "Q5", "Q4", "BF16", "Q8+mtp" };
static const char *const k_lrs[5] = { "1e-3", "2e-3", "4e-3", "8e-3", "16e-3" };
static const char *const k_batches[4] = { "16", "32", "64", "128" };
static const double k_grid[20] = { 1.02, 0.99, 0.97, 0.98, 1.04,
                                   1.00, 0.97, 0.95, 0.96, 1.03,
                                   0.99, 0.96, 0.94, NAN, 1.01,
                                   1.01, 0.98, 0.96, 0.97, 1.06 };

typedef enum {
    SCENE_SCATTER, SCENE_SCATTER_LABELS, SCENE_HEAT_SEQ, SCENE_HEAT_DIV, SCENE_CLOUD, SCENE_BIG_GRID
} scene_kind;

static scene_kind g_scene = SCENE_SCATTER;
static eli_draw_list *g_dl = NULL;
static test_trace_mark g_mark;
static double g_cloud_x[20000], g_cloud_y[20000];
static double g_big[300 * 400];

static void scene_series(void)
{
    switch (g_scene) {
    case SCENE_SCATTER:
        eli_chart_axes("tok/s", "val_bpb", ELI_CHART_AXIS_NONE, ELI_CHART_AXIS_NONE);
        eli_chart_scatter("quants", k_tok, k_bpb, 6, NULL);
        break;
    case SCENE_SCATTER_LABELS:
        eli_chart_scatter_ex("quants", k_tok, k_bpb, k_sizes, k_names, 6, NULL);
        break;
    case SCENE_HEAT_SEQ:
        eli_chart_axes("lr", "batch", ELI_CHART_AXIS_NONE, ELI_CHART_AXIS_NONE);
        eli_chart_heatmap("bpb", k_grid, 4, 5, k_batches, k_lrs, ELI_CHART_MAP_SEQUENTIAL, 0.0);
        break;
    case SCENE_HEAT_DIV:
        eli_chart_heatmap("ratio", k_grid, 4, 5, k_batches, k_lrs, ELI_CHART_MAP_DIVERGING, 1.0);
        break;
    case SCENE_CLOUD:
        eli_chart_scatter("cloud", g_cloud_x, g_cloud_y, 20000, NULL);
        break;
    case SCENE_BIG_GRID:
        eli_chart_heatmap("big", g_big, 300, 400, NULL, NULL, ELI_CHART_MAP_SEQUENTIAL, 0.0);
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

ELI_TEST(golden_scatter) { check_golden(SCENE_SCATTER, "scatter"); }
ELI_TEST(golden_scatter_sizes_labels) { check_golden(SCENE_SCATTER_LABELS, "scatter_labels"); }
ELI_TEST(golden_heatmap_sequential) { check_golden(SCENE_HEAT_SEQ, "heatmap_sequential"); }
ELI_TEST(golden_heatmap_diverging_nan) { check_golden(SCENE_HEAT_DIV, "heatmap_diverging"); }

/* ---------------------------------------------------------------------------
 * Colour maps
 * --------------------------------------------------------------------------- */

ELI_TEST(colormap_hits_its_stops) {
    ELI_ASSERT_EQ(eli_chart_colormap_sample(ELI_CHART_MAP_SEQUENTIAL, 0.0f),
                  ELI_COL32(0x44, 0x01, 0x54, 255));
    ELI_ASSERT_EQ(eli_chart_colormap_sample(ELI_CHART_MAP_SEQUENTIAL, 1.0f),
                  ELI_COL32(0xFD, 0xE7, 0x25, 255));
    ELI_ASSERT_EQ(eli_chart_colormap_sample(ELI_CHART_MAP_DIVERGING, 0.5f),
                  ELI_COL32(0xF7, 0xF7, 0xF7, 255));
    ELI_ASSERT_EQ(eli_chart_colormap_sample(ELI_CHART_MAP_DIVERGING, -3.0f),
                  ELI_COL32(0x21, 0x66, 0xAC, 255));
    ELI_ASSERT_EQ(eli_chart_contrast_text(ELI_COL32(0xFD, 0xE7, 0x25, 255)),
                  ELI_COL32(0, 0, 0, 255));
    ELI_ASSERT_EQ(eli_chart_contrast_text(ELI_COL32(0x44, 0x01, 0x54, 255)),
                  ELI_COL32(255, 255, 255, 255));
}

ELI_TEST(heatmap_diverging_range_is_symmetric) {
    eli_chart__series s = { .kind = ELI_CHART__HEATMAP, .ys = k_grid, .count = 20,
                            .rows = 4, .cols = 5, .map = ELI_CHART_MAP_DIVERGING,
                            .center = 1.0 };
    double lo, hi;
    eli_chart__heatmap_range(&s, &lo, &hi);
    ELI_ASSERT_FLT_NEAR(lo, 0.94, 1e-12);          /* 1 - max(|0.94-1|, |1.06-1|) */
    ELI_ASSERT_FLT_NEAR(hi, 1.06, 1e-12);
    s.map = ELI_CHART_MAP_SEQUENTIAL;
    eli_chart__heatmap_range(&s, &lo, &hi);
    ELI_ASSERT_FLT_NEAR(lo, 0.94, 1e-12);
    ELI_ASSERT_FLT_NEAR(hi, 1.06, 1e-12);
}

/* ---------------------------------------------------------------------------
 * Hover, thinning, merging, legend
 * --------------------------------------------------------------------------- */

ELI_TEST(hover_scatter_picks_point_within_reach) {
    eli_context *ctx = render_scene(SCENE_SCATTER);
    eli_chart_info info;
    ELI_ASSERT_TRUE(eli_chart_get_info(&info));
    double tx = (21.0 - info.x_min) / (info.x_max - info.x_min);
    double ty = (2.70 - info.y_min) / (info.y_max - info.y_min);
    float px = info.plot.x + (float)tx * info.plot.w, py = info.plot.y + info.plot.h * (float)(1 - ty);
    eli_io_add_mouse_pos_event(px + 3.0f, py - 2.0f);
    test_ui_frame(ui_chart);
    eli_chart_hover h;
    ELI_ASSERT_TRUE(eli_chart_get_hover(&h));
    ELI_ASSERT_EQ(h.items[0].index, 2);
    eli_io_add_mouse_pos_event(px + 30.0f, py + 30.0f);
    test_ui_frame(ui_chart);
    ELI_ASSERT_FALSE(eli_chart_get_hover(&h));
    test_ui_teardown(ctx);
}

ELI_TEST(hover_heatmap_reports_cell) {
    eli_context *ctx = render_scene(SCENE_HEAT_DIV);
    eli_chart_info info;
    ELI_ASSERT_TRUE(eli_chart_get_info(&info));
    eli_io_add_mouse_pos_event(info.plot.x + info.plot.w * (2.5f / 5.0f),
                               info.plot.y + info.plot.h * (2.5f / 4.0f));
    test_ui_frame(ui_chart);
    eli_chart_hover h;
    ELI_ASSERT_TRUE(eli_chart_get_hover(&h));
    ELI_ASSERT_EQ(h.row, 2);
    ELI_ASSERT_EQ(h.col, 2);
    ELI_ASSERT_FLT_NEAR(h.items[0].y, 0.94, 0.0);
    test_ui_teardown(ctx);
}

ELI_TEST(scatter_cloud_keeps_one_marker_per_cell) {
    unsigned seed = 99u;
    for (int i = 0; i < 20000; i++) {
        seed = seed * 1103515245u + 12345u;
        g_cloud_x[i] = (double)(seed >> 16 & 1023);
        seed = seed * 1103515245u + 12345u;
        g_cloud_y[i] = (double)(seed >> 16 & 1023);
    }
    eli_context *ctx = render_scene(SCENE_CLOUD);
    eli_chart_info info;
    ELI_ASSERT_TRUE(eli_chart_get_info(&info));
    int cells = ((int)(info.plot.w / 5.0f) + 1) * ((int)(info.plot.h / 5.0f) + 1);
    ELI_ASSERT_LE(info.drawn_points[0], cells);
    ELI_ASSERT_GT(info.drawn_points[0], cells / 2);  /* a uniform cloud fills most cells */
    test_ui_teardown(ctx);
}

ELI_TEST(heatmap_big_grid_merges_into_blocks) {
    for (int i = 0; i < 300 * 400; i++)
        g_big[i] = (double)(i % 997);
    eli_context *ctx = render_scene(SCENE_BIG_GRID);
    eli_chart_info info;
    ELI_ASSERT_TRUE(eli_chart_get_info(&info));
    ELI_ASSERT_LE(info.drawn_points[0], ELI_CHART_HEATMAP_MAX_CELLS);
    ELI_ASSERT_GT(info.drawn_points[0], 1000);
    test_ui_teardown(ctx);
}

ELI_TEST(heatmap_block_shows_extreme_value) {
    static const double v[4] = { 1.0, 5.0, NAN, 3.0 };
    eli_chart__series s = { .kind = ELI_CHART__HEATMAP, .ys = v, .count = 4, .rows = 2,
                            .cols = 2, .map = ELI_CHART_MAP_SEQUENTIAL };
    ELI_ASSERT_FLT_NEAR(eli_chart__heatmap_block(&s, 0, 0, 2, 2), 5.0, 0.0);
    s.map = ELI_CHART_MAP_DIVERGING;
    s.center = 4.0;
    ELI_ASSERT_FLT_NEAR(eli_chart__heatmap_block(&s, 0, 0, 2, 2), 1.0, 0.0);
    ELI_ASSERT_TRUE(isnan(eli_chart__heatmap_block(&s, 1, 0, 1, 1)));
}

ELI_TEST(legend_moves_to_the_emptiest_corner) {
    eli_context *ctx = render_scene(SCENE_SCATTER);
    eli_chart_info info;
    ELI_ASSERT_TRUE(eli_chart_get_info(&info));
    /* The Q4 point sits in the top-right corner, so the legend goes top-left. */
    ELI_ASSERT_LT(info.legend.x, info.plot.x + info.plot.w * 0.5f);
    ELI_ASSERT_LT(info.legend.y, info.plot.y + info.plot.h * 0.5f);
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
    eli_set_allocator_functions(count_alloc, count_free, NULL);
    eli_context *ctx = test_ui_setup();
    static const scene_kind scenes[] = { SCENE_SCATTER_LABELS, SCENE_HEAT_DIV, SCENE_CLOUD,
                                         SCENE_BIG_GRID };
    for (int k = 0; k < (int)(sizeof(scenes) / sizeof(scenes[0])); k++) {
        g_scene = scenes[k];
        eli_io_add_mouse_pos_event(200.0f, 150.0f);
        test_ui_frames(ui_chart, 100);
        long before = g_calls;
        test_ui_frames(ui_chart, 100);
        ELI_ASSERT_EQ(g_calls - before, 0);
    }
    test_ui_teardown(ctx);
    eli_set_allocator_functions(NULL, NULL, NULL);
}

ELI_TEST_MAIN()
