/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file test_diagram_xychart.c
 * @brief xychart-beta: every syntax form parses (categories, numeric range,
 *        y range, title, horizontal, several series, number forms), errors name
 *        line and column, the drawn geometry equals a hand-written
 *        eli_chart_* chart with the same data (and a golden), zero allocations
 *        on a cache hit, and a mutation fuzz that never crashes.
 *
 * Goldens: tests/goldens/diagram_xychart/ (ELI_UPDATE_GOLDENS=1 rewrites).
 *
 * @status Diagram xy chart.
 * @issues None
 * @todo None
 */
#include "eli_test.h"
#include "eli_test_trace.h"
#include "eli_test_ui.h"

#define SUITE "diagram_xychart"

static const char *const k_xy =
    "xychart-beta\n"
    "  title \"Final val_bpb by arm\"\n"
    "  x-axis [bl_b0, L1, \"L2 deep\", L3]\n"
    "  y-axis \"val_bpb\" 2.4 --> 3.0\n"
    "  bar [2.65, 2.61, 2.58, 2.63]\n"
    "  line [2.66, 2.60, 2.62, 2.60]\n";

static eli_diagram__entry g_entry;

static eli_diagram__entry *parse(const char *text)
{
    eli_diagram__entry_free(&g_entry);
    g_entry.used = true;
    eli_diagram__entry_set_text(&g_entry, text, (int)strlen(text));
    return &g_entry;
}

static const eli_diagram_error *error_at(const eli_diagram__entry *e, int i)
{
    return &ELI_DIAGRAM__AT(e->errors, eli_diagram_error, i);
}

static const char *name_at(const eli_diagram__entry *e, int i)
{
    return ELI_DIAGRAM__AT(e->xy.name_ptrs, const char *, i);
}

static double value_at(const eli_diagram__entry *e, int i)
{
    return ELI_DIAGRAM__AT(e->xy.values, double, i);
}

/* ---------------------------------------------------------------------------
 * Parsing
 * --------------------------------------------------------------------------- */

ELI_TEST(parse_full_chart) {
    eli_diagram__entry *e = parse(k_xy);
    ELI_ASSERT_EQ(e->errors.count, 0);
    ELI_ASSERT_EQ(e->kind, ELI_DIAGRAM__KIND_XYCHART);
    ELI_ASSERT_EQ(e->xy.category_count, 4);
    ELI_ASSERT_STR_EQ(name_at(e, 2), "L2 deep");
    ELI_ASSERT_STR_EQ(name_at(e, 4), "bar 1");
    ELI_ASSERT_STR_EQ(name_at(e, 5), "line 1");
    ELI_ASSERT_TRUE(e->xy.y_range);
    ELI_ASSERT_FLT_NEAR(e->xy.y_lo, 2.4, 0.0);
    ELI_ASSERT_FLT_NEAR(e->xy.y_hi, 3.0, 0.0);
    ELI_ASSERT_STR_EQ(eli_diagram__xy_text(&e->xy, e->xy.title_at), "Final val_bpb by arm");
    ELI_ASSERT_STR_EQ(eli_diagram__xy_text(&e->xy, e->xy.y_label_at), "val_bpb");
    ELI_ASSERT_EQ(e->xy.series.count, 2);
    ELI_ASSERT_FLT_NEAR(value_at(e, 5), 2.60, 0.0);
}

ELI_TEST(parse_numbers_range_horizontal_bare_title) {
    eli_diagram__entry *e = parse("xychart-beta horizontal\ntitle Seeds per arm\n"
                                  "x-axis \"lr\" 1 --> 4\nbar [-1.5, 2e3, +0.25, 7E-2]\n"
                                  "y-axis \"n\" [0 --> 10]\n");
    ELI_ASSERT_EQ(e->errors.count, 0);
    ELI_ASSERT_TRUE(e->xy.horizontal);
    ELI_ASSERT_STR_EQ(eli_diagram__xy_text(&e->xy, e->xy.title_at), "Seeds per arm");
    ELI_ASSERT_FLT_NEAR(value_at(e, 0), -1.5, 0.0);
    ELI_ASSERT_FLT_NEAR(value_at(e, 1), 2000.0, 0.0);
    ELI_ASSERT_FLT_NEAR(value_at(e, 2), 0.25, 0.0);
    ELI_ASSERT_FLT_NEAR(value_at(e, 3), 0.07, 1e-17);
    ELI_ASSERT_STR_EQ(name_at(e, 0), "1");          /* numeric range labels the points */
    ELI_ASSERT_STR_EQ(name_at(e, 3), "4");
    ELI_ASSERT_FLT_NEAR(e->xy.y_hi, 10.0, 0.0);
    e = parse("xychart-beta\nline [3, 1, 2]\n");
    ELI_ASSERT_EQ(e->errors.count, 0);
    ELI_ASSERT_STR_EQ(name_at(e, 0), "1");          /* no x-axis: 1..n */
}

ELI_TEST(errors_name_line_and_column) {
    eli_diagram__entry *e = parse("xychart-beta\nx-axis [a, b, c]\nbar [1, 2]\n");
    ELI_ASSERT_EQ(e->errors.count, 1);
    ELI_ASSERT_EQ(error_at(e, 0)->line, 3);
    ELI_ASSERT_STR_EQ(error_at(e, 0)->message, "2 values for 3 categories");
    e = parse("xychart-beta\nbar [1, x]\n");
    ELI_ASSERT_EQ(error_at(e, 0)->line, 2);
    ELI_ASSERT_EQ(error_at(e, 0)->col, 9);
    ELI_ASSERT_STR_EQ(error_at(e, 0)->message, "expected a number");
    e = parse("xychart-beta\nbar [1, 2\n");
    ELI_ASSERT_STR_EQ(error_at(e, 0)->message, "expected ',' or ']'");
    e = parse("xychart-beta\ny-axis \"v\" 5 --> 1\nbar [1]\n");
    ELI_ASSERT_STR_EQ(error_at(e, 0)->message, "the range must increase");
    e = parse("xychart-beta\npie [1]\n");
    ELI_ASSERT_STR_EQ(error_at(e, 0)->message, "expected title, x-axis, y-axis, bar or line");
    e = parse("xychart-beta\ntitle x\n");
    ELI_ASSERT_STR_EQ(error_at(e, 0)->message, "no bar or line series");
    e = parse("xychart-beta horizontal\nline [1, 2]\n");
    ELI_ASSERT_STR_EQ(error_at(e, 0)->message,
                      "line series in a horizontal xychart are not supported");
    e = parse("xychart-beta\nbar [1] extra\n");
    ELI_ASSERT_STR_EQ(error_at(e, 0)->message, "unexpected text after the statement");
    e = parse("xychart-beta\nbar [1e]\n");
    ELI_ASSERT_STR_EQ(error_at(e, 0)->message, "expected digits after the exponent");
    eli_diagram__entry_free(&g_entry);
}

ELI_TEST(limits_are_errors) {
    static char text[4096];
    int n = snprintf(text, sizeof(text), "xychart-beta\nbar [");
    for (int i = 0; i <= ELI_DIAGRAM_XY_MAX_VALUES; i++)
        n += snprintf(text + n, sizeof(text) - (size_t)n, "%d,", i);
    snprintf(text + n - 1, sizeof(text) - (size_t)n + 1, "]\n");
    eli_diagram__entry *e = parse(text);
    ELI_ASSERT_STR_EQ(error_at(e, 0)->message, "more than 256 values");
    eli_diagram__entry_free(&g_entry);
}

/* ---------------------------------------------------------------------------
 * Drawing: the same geometry as a hand-written chart
 * --------------------------------------------------------------------------- */

static bool g_by_text = true;
static const char *g_text = NULL;
static eli_draw_list *g_dl = NULL;
static test_trace_mark g_mark;

static void ui_xy(void)
{
    static const char *const cats[4] = { "bl_b0", "L1", "L2 deep", "L3" };
    static const double bars[4] = { 2.65, 2.61, 2.58, 2.63 };
    static const double line[4] = { 2.66, 2.60, 2.62, 2.60 };
    eli_set_next_window_pos(eli_make_vec2(0, 0), 0, eli_make_vec2(0, 0));
    eli_set_next_window_size(eli_make_vec2(480, 360), 0);
    eli_begin("XY", NULL, ELI_WINDOW_NO_DECORATION | ELI_WINDOW_NO_MOVE |
                              ELI_WINDOW_NO_SAVED_SETTINGS);
    g_dl = eli_get_window_draw_list();
    g_mark = test_trace_mark_now(g_dl);
    if (g_by_text) {
        eli_diagram("##xy", g_text, eli_make_vec2(440, 280));
    } else {
        eli_text("%s", "Final val_bpb by arm");
        if (eli_chart_begin("##xy", eli_make_vec2(440, 280), ELI_CHART_NONE)) {
            eli_chart_axes(NULL, "val_bpb", ELI_CHART_AXIS_NONE, ELI_CHART_AXIS_NONE);
            eli_chart_set_categories(cats, 4);
            eli_chart_set_y_domain(2.4, 3.0);
            eli_chart_bars("bar 1", bars, NULL, NULL, 4, NULL);
            eli_chart_line("line 1", NULL, line, 4, NULL);
            eli_chart_end();
        }
    }
    eli_end();
}

static test_trace_buf render(bool by_text)
{
    eli_context *ctx = test_ui_setup();
    g_by_text = by_text;
    g_text = k_xy;
    eli_io_add_mouse_pos_event(-100.0f, -100.0f);
    test_ui_frames(ui_xy, 2);
    test_trace_buf b = test_trace_capture(g_dl, g_mark);
    test_ui_teardown(ctx);
    return b;
}

ELI_TEST(text_chart_equals_hand_written_chart) {
    test_trace_buf a = render(true), b = render(false);
    ELI_ASSERT_GT((long)a.len, 1000L);
    ELI_ASSERT_TRUE(a.len == b.len && memcmp(a.data, b.data, a.len) == 0);
    free(a.data);
    free(b.data);
}

ELI_TEST(golden_xychart) {
    eli_context *ctx = test_ui_setup();
    g_by_text = true;
    g_text = k_xy;
    eli_io_add_mouse_pos_event(-100.0f, -100.0f);
    test_ui_frames(ui_xy, 2);
    ELI_ASSERT_TRUE(test_trace_check(g_dl, g_mark, SUITE, "xychart"));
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

ELI_TEST(cache_hit_allocates_nothing) {
    eli_set_allocator_functions(count_alloc, count_free, NULL);
    eli_context *ctx = test_ui_setup();
    g_by_text = true;
    g_text = k_xy;
    eli_io_add_mouse_pos_event(200.0f, 200.0f);
    test_ui_frames(ui_xy, 50);
    long before = g_calls;
    test_ui_frames(ui_xy, 100);
    ELI_ASSERT_EQ(g_calls - before, 0);
    test_ui_teardown(ctx);
    eli_set_allocator_functions(NULL, NULL, NULL);
}

ELI_TEST(fuzz_mutations_never_crash) {
    eli_context *ctx = test_ui_setup();
    static const char alphabet[] = "[],\"-->.+e0123456789 \nabxy";
    char buf[512];
    unsigned seed = 77u;
    int ok = 0, errored = 0;
    for (int it = 0; it < 5000; it++) {
        int len = (int)strlen(k_xy);
        memcpy(buf, k_xy, (size_t)len);
        int edits = 1 + (int)((seed >> 3) % 5);
        for (int k = 0; k < edits; k++) {
            seed = seed * 1103515245u + 12345u;
            int at = (int)((seed >> 8) % (unsigned)(len > 0 ? len : 1));
            int op = (int)((seed >> 4) % 4);
            char ch = alphabet[(seed >> 16) % (sizeof(alphabet) - 1)];
            if (op == 0 && len > 0) {
                buf[at] = ch;
            } else if (op == 1 && len < (int)sizeof(buf) - 1) {
                memmove(buf + at + 1, buf + at, (size_t)(len - at));
                buf[at] = ch;
                len++;
            } else if (op == 2 && len > 0) {
                memmove(buf + at, buf + at + 1, (size_t)(len - at - 1));
                len--;
            } else {
                len = at;
            }
        }
        eli_diagram__entry_free(&g_entry);
        g_entry.used = true;
        eli_diagram__entry_set_text(&g_entry, buf, len);
        if (g_entry.errors.count > 0) {
            errored++;
        } else {
            ok++;
            ELI_ASSERT_EQ(g_entry.xy.name_ptrs.count,
                          g_entry.xy.category_count + g_entry.xy.series.count);
        }
    }
    ELI_ASSERT_GT(ok, 200);
    ELI_ASSERT_GT(errored, 200);
    eli_diagram__entry_free(&g_entry);
    test_ui_teardown(ctx);
}

ELI_TEST_MAIN()
