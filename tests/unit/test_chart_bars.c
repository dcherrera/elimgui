/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file test_chart_bars.c
 * @brief Bars and box/strip plots: goldens (grouped bars with error whiskers,
 *        horizontal bars, box, strip), quartiles and whiskers against hand
 *        values, the heapsort, category hover for bars and boxes, the value
 *        axis reaching 0 for bars, numeric labels without names, a colour per
 *        bar (eli_chart_bars_colored), and zero allocations at steady state.
 *
 * Goldens: tests/goldens/chart_bars/ (ELI_UPDATE_GOLDENS=1 rewrites).
 *
 * @status Chart bars and boxes.
 * @issues None
 * @todo None
 */
#include "eli_test.h"
#include "eli_test_trace.h"
#include "eli_test_ui.h"

#define SUITE "chart_bars"

static const char *const k_arms[4] = { "bl_b0", "L1", "L2", "L3" };
static const double k_final[4] = { 2.65, 2.61, 2.58, 2.63 };
static const double k_lo[4] = { 2.63, 2.58, 2.55, 2.59 };
static const double k_hi[4] = { 2.67, 2.63, 2.60, 2.68 };
static const double k_other[4] = { 2.66, 2.60, 2.62, 2.60 };
static const double k_seeds[24] = { 2.64, 2.65, 2.66, 2.63, 2.67, 2.65,
                                    2.60, 2.61, 2.62, 2.58, 2.63, 2.61,
                                    2.56, 2.57, 2.58, 2.55, 2.60, 2.70,
                                    2.62, 2.63, 2.59, 2.64, 2.68, NAN };
static const int k_counts[4] = { 6, 6, 6, 6 };

typedef enum { SCENE_BARS, SCENE_HBARS, SCENE_BOX, SCENE_STRIP, SCENE_UNNAMED, SCENE_COLORED,
               SCENE_COLORED_NULL } scene_kind;

#define RED  0xff0000ffu   /* ELI_COL32 order: A B G R */
#define BLUE 0xffff0000u
static const eli_col32 k_bar_colors[4] = { RED, 0u, BLUE, RED };

static scene_kind g_scene = SCENE_BARS;
static eli_draw_list *g_dl = NULL;
static test_trace_mark g_mark;

static void scene_series(void)
{
    eli_chart_line_style strip = { ELI_CHART_SERIES_STRIP, 0, 0.0f };
    switch (g_scene) {
    case SCENE_BARS:
    case SCENE_HBARS:
        eli_chart_axes(NULL, "final val_bpb", ELI_CHART_AXIS_NONE, ELI_CHART_AXIS_NONE);
        eli_chart_set_categories(k_arms, 4);
        eli_chart_bars("lr 8e-3", k_final, k_lo, k_hi, 4, NULL);
        eli_chart_bars("lr 4e-3", k_other, NULL, NULL, 4, NULL);
        break;
    case SCENE_BOX:
        eli_chart_set_categories(k_arms, 4);
        eli_chart_box("seeds", k_seeds, k_counts, 4, NULL);
        break;
    case SCENE_STRIP:
        eli_chart_set_categories(k_arms, 4);
        eli_chart_box("seeds", k_seeds, k_counts, 4, &strip);
        break;
    case SCENE_UNNAMED:
        eli_chart_bars("v", k_final, NULL, NULL, 4, NULL);
        break;
    case SCENE_COLORED:
        eli_chart_set_categories(k_arms, 4);
        eli_chart_bars_colored("by outcome", k_final, k_lo, k_hi, k_bar_colors, 4, NULL);
        break;
    case SCENE_COLORED_NULL:
        eli_chart_set_categories(k_arms, 4);
        eli_chart_bars_colored("by outcome", k_final, k_lo, k_hi, NULL, 4, NULL);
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
    eli_chart_flags flags = (g_scene == SCENE_HBARS) ? ELI_CHART_HORIZONTAL : ELI_CHART_NONE;
    if (eli_chart_begin("##chart", eli_make_vec2(420, 300), flags)) {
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

ELI_TEST(golden_grouped_bars_with_errors) { check_golden(SCENE_BARS, "grouped_bars"); }
ELI_TEST(golden_horizontal_bars) { check_golden(SCENE_HBARS, "horizontal_bars"); }
ELI_TEST(golden_box) { check_golden(SCENE_BOX, "box"); }
ELI_TEST(golden_strip) { check_golden(SCENE_STRIP, "strip"); }

/* ---------------------------------------------------------------------------
 * Statistics
 * --------------------------------------------------------------------------- */

ELI_TEST(box_quartiles_whiskers_match_hand_values) {
    static const double v[12] = { 7, 3, 10, 1, 30, 5, 2, 9, 6, 4, 8, NAN };
    static const int counts[1] = { 12 };
    eli_chart__series s = { .kind = ELI_CHART__BOX, .ys = v, .group_counts = counts, .count = 1 };
    eli_chart_box_stats st;
    const double *sorted = NULL;
    ELI_ASSERT_TRUE(eli_chart__box_stats(&s, 0, &st, &sorted));
    ELI_ASSERT_EQ(st.n, 11);                       /* NaN ignored */
    ELI_ASSERT_FLT_NEAR(st.q1, 3.5, 1e-12);        /* type 7: h = 2.5 */
    ELI_ASSERT_FLT_NEAR(st.median, 6.0, 1e-12);
    ELI_ASSERT_FLT_NEAR(st.q3, 8.5, 1e-12);
    ELI_ASSERT_FLT_NEAR(st.whisker_lo, 1.0, 0.0);
    ELI_ASSERT_FLT_NEAR(st.whisker_hi, 10.0, 0.0); /* 30 is past q3 + 1.5 IQR = 16 */
    ELI_ASSERT_FLT_NEAR(st.max, 30.0, 0.0);
    eli_chart_shutdown();
}

ELI_TEST(heapsort_sorts_like_qsort_reference) {
    static double a[997], b[997];
    unsigned seed = 7u;
    for (int i = 0; i < 997; i++) {
        seed = seed * 1103515245u + 12345u;
        a[i] = b[i] = (double)((int)(seed >> 8) % 2000) - 1000.0;
    }
    eli_chart__sort(a, 997);
    /* Reference: insertion sort. */
    for (int i = 1; i < 997; i++) {
        double x = b[i];
        int j = i - 1;
        while (j >= 0 && b[j] > x) {
            b[j + 1] = b[j];
            j--;
        }
        b[j + 1] = x;
    }
    ELI_ASSERT_EQ(memcmp(a, b, sizeof(a)), 0);
    double one = 4.0;
    eli_chart__sort(&one, 1);
    ELI_ASSERT_FLT_NEAR(one, 4.0, 0.0);
}

/* ---------------------------------------------------------------------------
 * Layout and hover
 * --------------------------------------------------------------------------- */

ELI_TEST(bars_value_axis_reaches_zero_and_categories_span) {
    eli_context *ctx = render_scene(SCENE_BARS);
    eli_chart_info info;
    ELI_ASSERT_TRUE(eli_chart_get_info(&info));
    ELI_ASSERT_FLT_NEAR(info.y_min, 0.0, 0.0);
    ELI_ASSERT_GT(info.y_max, 2.68);
    ELI_ASSERT_FLT_NEAR(info.x_min, -0.5, 0.0);
    ELI_ASSERT_FLT_NEAR(info.x_max, 3.5, 0.0);
    ELI_ASSERT_EQ(info.x_ticks.count, 0);
    ELI_ASSERT_EQ(info.drawn_points[0], 4);
    test_ui_teardown(ctx);
}

ELI_TEST(horizontal_puts_categories_on_y) {
    eli_context *ctx = render_scene(SCENE_HBARS);
    eli_chart_info info;
    ELI_ASSERT_TRUE(eli_chart_get_info(&info));
    ELI_ASSERT_FLT_NEAR(info.y_min, -0.5, 0.0);
    ELI_ASSERT_FLT_NEAR(info.y_max, 3.5, 0.0);
    ELI_ASSERT_FLT_NEAR(info.x_min, 0.0, 0.0);
    ELI_ASSERT_GT(info.x_ticks.count, 1);
    test_ui_teardown(ctx);
}

ELI_TEST(hover_bars_reports_category_and_errors) {
    eli_context *ctx = render_scene(SCENE_BARS);
    eli_chart_info info;
    ELI_ASSERT_TRUE(eli_chart_get_info(&info));
    eli_io_add_mouse_pos_event(info.plot.x + info.plot.w * (2.5f / 4.0f),
                               info.plot.y + info.plot.h * 0.5f);
    test_ui_frame(ui_chart);
    eli_chart_hover h;
    ELI_ASSERT_TRUE(eli_chart_get_hover(&h));
    ELI_ASSERT_EQ(h.category, 2);
    ELI_ASSERT_EQ(h.count, 2);
    ELI_ASSERT_FLT_NEAR(h.items[0].y, k_final[2], 0.0);
    ELI_ASSERT_TRUE(h.items[0].has_band);
    ELI_ASSERT_FLT_NEAR(h.items[0].lo, k_lo[2], 0.0);
    ELI_ASSERT_FALSE(h.items[1].has_band);
    test_ui_teardown(ctx);
}

ELI_TEST(hover_box_reports_median_quartiles_n) {
    eli_context *ctx = render_scene(SCENE_BOX);
    eli_chart_info info;
    ELI_ASSERT_TRUE(eli_chart_get_info(&info));
    eli_io_add_mouse_pos_event(info.plot.x + info.plot.w * (3.5f / 4.0f),
                               info.plot.y + info.plot.h * 0.5f);
    test_ui_frame(ui_chart);
    eli_chart_hover h;
    ELI_ASSERT_TRUE(eli_chart_get_hover(&h));
    ELI_ASSERT_EQ(h.category, 3);
    ELI_ASSERT_EQ(h.items[0].n, 5);                /* the NaN seed is ignored */
    ELI_ASSERT_FLT_NEAR(h.items[0].y, 2.63, 1e-12);  /* median of 2.59..2.68 */
    test_ui_teardown(ctx);
}

ELI_TEST(unnamed_categories_use_indices) {
    eli_context *ctx = render_scene(SCENE_UNNAMED);
    char buf[16];
    ELI_ASSERT_STR_EQ(eli_chart__category_label(2, buf, sizeof(buf)), "2");
    eli_chart_info info;
    ELI_ASSERT_TRUE(eli_chart_get_info(&info));
    ELI_ASSERT_FLT_NEAR(info.x_max, 3.5, 0.0);
    test_ui_teardown(ctx);
}

/** Vertices drawn in `col` since the scene's mark. */
static int count_col(eli_col32 col)
{
    int n = 0;
    for (uint32_t i = g_mark.vtx; i < g_dl->vtx_count; i++)
        n += g_dl->vtx[i].col == col;
    return n;
}

ELI_TEST(bars_colored_fill_each_bar_in_its_colour) {
    eli_context *ctx = render_scene(SCENE_COLORED);
    eli_col32 series = eli_chart_series_color(0);
    ELI_ASSERT_EQ(count_col(RED), 8);    /* bars 0 and 3: a quad each */
    ELI_ASSERT_EQ(count_col(BLUE), 4);   /* bar 2 */
    ELI_ASSERT_GE(count_col(series), 8); /* bar 1 (alpha 0 keeps it) and the legend swatch */
    test_ui_teardown(ctx);
}

ELI_TEST(bars_colored_null_colors_is_plain_bars) {
    eli_context *ctx = render_scene(SCENE_COLORED_NULL);
    ELI_ASSERT_EQ(count_col(RED), 0);
    ELI_ASSERT_EQ(count_col(BLUE), 0);
    ELI_ASSERT_GE(count_col(eli_chart_series_color(0)), 20);   /* 4 bars + the swatch */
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
    static const scene_kind scenes[] = { SCENE_BARS, SCENE_HBARS, SCENE_BOX, SCENE_STRIP, SCENE_COLORED };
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
