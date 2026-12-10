/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file test_diagram_timeline_gantt.c
 * @brief Timeline and gantt diagrams: civil-date math (leap years, month ends,
 *        round trips), timeline parsing, gantt parsing (tags, ids, `after`
 *        chains incl. forward references, durations, previous-task starts),
 *        errors with line and column (unknown id, cycle, missing start, end
 *        before start, unsupported keywords), goldens, gantt hover, zero
 *        allocations on a cache hit, and a mutation fuzz.
 *
 * Goldens: tests/goldens/diagram_timeline_gantt/ (ELI_UPDATE_GOLDENS=1 rewrites).
 *
 * @status Diagram timeline and gantt.
 * @issues None
 * @todo None
 */
#include "eli_test.h"
#include "eli_test_trace.h"
#include "eli_test_ui.h"

#define SUITE "diagram_timeline_gantt"

static const char *const k_timeline =
    "timeline\n  title Assay rollout\n  section Build\n"
    "    12-03 : store : writer\n    12-05 : mirror\n  section Use\n"
    "    12-08 : Research view : charts\n         : picker\n    12-12 : diagrams\n";

static const char *const k_gantt =
    "gantt\n  title Charts plan\n  dateFormat YYYY-MM-DD\n"
    "  section Charts\n    Core + line :done, p1, 2026-12-10, 1d\n"
    "    Bars + box :done, p2, after p1, 1d\n"
    "    Scatter + heat :active, p3, after p2, 2d\n"
    "  section Diagrams\n    Flowchart :crit, p4, after p3, 3d\n"
    "    XY chart :p5, after p4, 1w\n    Release :milestone, after p5, 0d\n";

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

static const eli_diagram__task *task(const eli_diagram__entry *e, int i)
{
    return &ELI_DIAGRAM__AT(e->gantt.tasks, eli_diagram__task, i);
}

static int day(int y, int m, int d)
{
    return eli_diagram_date_to_days(y, m, d);
}

/* ---------------------------------------------------------------------------
 * Dates
 * --------------------------------------------------------------------------- */

ELI_TEST(date_math_leap_years_and_round_trips) {
    ELI_ASSERT_EQ(day(1970, 1, 1), 0);
    ELI_ASSERT_EQ(day(2000, 3, 1) - day(2000, 2, 28), 2);   /* 2000 is leap */
    ELI_ASSERT_EQ(day(1900, 3, 1) - day(1900, 2, 28), 1);   /* 1900 is not */
    ELI_ASSERT_EQ(day(2024, 1, 1) - day(2023, 1, 1), 365);
    ELI_ASSERT_EQ(day(2025, 1, 1) - day(2024, 1, 1), 366);
    ELI_ASSERT_EQ(day(1969, 12, 31), -1);
    int d = 0;
    ELI_ASSERT_TRUE(eli_diagram_date_parse("2024-02-29", 10, &d));
    ELI_ASSERT_FALSE(eli_diagram_date_parse("2023-02-29", 10, &d));
    ELI_ASSERT_FALSE(eli_diagram_date_parse("1900-02-29", 10, &d));
    ELI_ASSERT_FALSE(eli_diagram_date_parse("2026-04-31", 10, &d));
    ELI_ASSERT_FALSE(eli_diagram_date_parse("2026-13-01", 10, &d));
    ELI_ASSERT_FALSE(eli_diagram_date_parse("2026-1-01x", 10, &d));
    ELI_ASSERT_TRUE(eli_diagram_date_parse("2026-12-31", 10, &d));
    for (int z = -200000; z <= 200000; z += 37) {
        int y, m, dd;
        eli_diagram_date_from_days(z, &y, &m, &dd);
        ELI_ASSERT_EQ(day(y, m, dd), z);
        ELI_ASSERT_TRUE(m >= 1 && m <= 12 && dd >= 1 && dd <= eli_diagram_date_month_days(y, m));
    }
    char buf[16];
    eli_diagram_date_format(day(2026, 12, 10), buf, sizeof(buf));
    ELI_ASSERT_STR_EQ(buf, "2026-12-10");
}

/* ---------------------------------------------------------------------------
 * Timeline
 * --------------------------------------------------------------------------- */

ELI_TEST(timeline_parses_sections_periods_events) {
    eli_diagram__entry *e = parse(k_timeline);
    ELI_ASSERT_EQ(e->errors.count, 0);
    ELI_ASSERT_EQ(e->kind, ELI_DIAGRAM__KIND_TIMELINE);
    ELI_ASSERT_EQ(e->timeline.sections.count, 2);
    ELI_ASSERT_EQ(e->timeline.periods.count, 4);
    ELI_ASSERT_EQ(e->timeline.events.count, 7);      /* store writer mirror RV charts picker diagrams */
    const eli_diagram__tl_event *picker =
        &ELI_DIAGRAM__AT(e->timeline.events, eli_diagram__tl_event, 5);
    ELI_ASSERT_EQ(picker->period, 2);                /* the ':' line continues 12-08 */
    ELI_ASSERT_EQ(ELI_DIAGRAM__AT(e->timeline.periods, eli_diagram__tl_period, 3).section, 1);
}

ELI_TEST(timeline_errors) {
    eli_diagram__entry *e = parse("timeline\n  : orphan\n");
    ELI_ASSERT_EQ(error_at(e, 0)->line, 2);
    ELI_ASSERT_EQ(error_at(e, 0)->col, 3);
    ELI_ASSERT_STR_EQ(error_at(e, 0)->message, "an event line needs a period above it");
    e = parse("timeline\n  title only\n");
    ELI_ASSERT_STR_EQ(error_at(e, 0)->message, "no periods");
    e = parse("timeline extra\n2026 : a\n");
    ELI_ASSERT_STR_EQ(error_at(e, 0)->message, "unexpected text after 'timeline'");
    eli_diagram__entry_free(&g_entry);
}

/* ---------------------------------------------------------------------------
 * Gantt
 * --------------------------------------------------------------------------- */

ELI_TEST(gantt_resolves_chains_durations_tags) {
    eli_diagram__entry *e = parse(k_gantt);
    ELI_ASSERT_EQ(e->errors.count, 0);
    ELI_ASSERT_EQ(e->gantt.tasks.count, 6);
    ELI_ASSERT_EQ(task(e, 0)->start, day(2026, 12, 10));
    ELI_ASSERT_EQ(task(e, 0)->end, day(2026, 12, 11));
    ELI_ASSERT_EQ(task(e, 2)->start, day(2026, 12, 12));
    ELI_ASSERT_EQ(task(e, 4)->end - task(e, 4)->start, 7);   /* 1w */
    ELI_ASSERT_TRUE(task(e, 0)->done && task(e, 2)->active && task(e, 3)->crit);
    ELI_ASSERT_TRUE(task(e, 5)->milestone);
    ELI_ASSERT_EQ(task(e, 5)->start, task(e, 4)->end);
    ELI_ASSERT_EQ(task(e, 3)->section, 1);
    ELI_ASSERT_EQ(e->gantt.first_day, day(2026, 12, 10));
    ELI_ASSERT_EQ(e->gantt.last_day, task(e, 5)->end);
}

ELI_TEST(gantt_forward_reference_previous_start_end_date) {
    eli_diagram__entry *e = parse("gantt\n  b :b, after a, 2d\n  a :a, 2026-01-30, 2026-02-02\n"
                                  "  c :3d\n  d :after b a, 1d\n");
    ELI_ASSERT_EQ(e->errors.count, 0);
    ELI_ASSERT_EQ(task(e, 1)->end, day(2026, 2, 2));
    ELI_ASSERT_EQ(task(e, 0)->start, day(2026, 2, 2));    /* after a, written before a */
    ELI_ASSERT_EQ(task(e, 2)->start, task(e, 1)->end);   /* no start: previous task's end */
    ELI_ASSERT_EQ(task(e, 3)->start, task(e, 0)->end);   /* after b a: the later end */
}

ELI_TEST(gantt_errors_name_line_and_column) {
    eli_diagram__entry *e = parse("gantt\n  a :a, 2026-01-01, 1d\n  b :after zz, 1d\n");
    ELI_ASSERT_EQ(e->errors.count, 1);
    ELI_ASSERT_EQ(error_at(e, 0)->line, 3);
    ELI_ASSERT_EQ(error_at(e, 0)->col, 12);
    ELI_ASSERT_STR_EQ(error_at(e, 0)->message, "no task has the id 'zz'");
    e = parse("gantt\n  a :a, after b, 1d\n  b :b, after a, 1d\n");
    ELI_ASSERT_STR_EQ(error_at(e, 0)->message, "tasks wait on each other in a cycle");
    ELI_ASSERT_EQ(error_at(e, 0)->line, 2);
    e = parse("gantt\n  a :2d\n");
    ELI_ASSERT_STR_EQ(error_at(e, 0)->message, "the first task needs a start date");
    e = parse("gantt\n  a :2026-01-05, 2026-01-01\n");
    ELI_ASSERT_STR_EQ(error_at(e, 0)->message, "the task ends before it starts");
    e = parse("gantt\n  excludes weekends\n  a :2026-01-01, 1d\n");
    ELI_ASSERT_STR_EQ(error_at(e, 0)->message, "'excludes' is not supported");
    e = parse("gantt\n  dateFormat DD-MM-YYYY\n");
    ELI_ASSERT_STR_EQ(error_at(e, 0)->message, "only dateFormat YYYY-MM-DD is supported");
    e = parse("gantt\n  a :2026-01-01, soon\n");
    ELI_ASSERT_EQ(error_at(e, 0)->col, 18);
    e = parse("gantt\n  no colon here\n");
    ELI_ASSERT_STR_EQ(error_at(e, 0)->message, "expected 'name : dates' for a task");
    e = parse("gantt\n  title x\n");
    ELI_ASSERT_STR_EQ(error_at(e, 0)->message, "no tasks");
    eli_diagram__entry_free(&g_entry);
}

/* ---------------------------------------------------------------------------
 * Widget
 * --------------------------------------------------------------------------- */

static const char *g_text = NULL;
static eli_draw_list *g_dl = NULL;
static test_trace_mark g_mark;

static void ui_diagram(void)
{
    eli_set_next_window_pos(eli_make_vec2(0, 0), 0, eli_make_vec2(0, 0));
    eli_set_next_window_size(eli_make_vec2(640, 400), 0);
    eli_begin("Diagram", NULL, ELI_WINDOW_NO_DECORATION | ELI_WINDOW_NO_MOVE |
                                   ELI_WINDOW_NO_SAVED_SETTINGS);
    g_dl = eli_get_window_draw_list();
    g_mark = test_trace_mark_now(g_dl);
    eli_diagram("##d", g_text, eli_make_vec2(0, 0));
    eli_end();
}

static void check_golden(const char *text, const char *name)
{
    eli_context *ctx = test_ui_setup();
    g_text = text;
    eli_io_add_mouse_pos_event(-100.0f, -100.0f);
    test_ui_frames(ui_diagram, 2);
    ELI_ASSERT_TRUE(test_trace_check(g_dl, g_mark, SUITE, name));
    test_ui_teardown(ctx);
}

ELI_TEST(golden_timeline) { check_golden(k_timeline, "timeline"); }
ELI_TEST(golden_gantt) { check_golden(k_gantt, "gantt"); }

ELI_TEST(gantt_hover_finds_the_row) {
    eli_context *ctx = test_ui_setup();
    g_text = k_gantt;
    test_ui_frames(ui_diagram, 2);
    eli_diagram__entry *e = NULL;
    for (int i = 0; i < g_eli_diagram_cache.count && e == NULL; i++)
        if (ELI_DIAGRAM__AT(g_eli_diagram_cache, eli_diagram__entry, i).used)
            e = &ELI_DIAGRAM__AT(g_eli_diagram_cache, eli_diagram__entry, i);
    ELI_ASSERT_NOT_NULL(e);
    eli_diagram__gantt_geom m = eli_diagram__gantt_layout(e->text, &e->gantt,
                                                          eli_make_vec2(8.0f, 8.0f), 624.0f);
    eli_io_add_mouse_pos_event(m.plot_x + 20.0f, m.rows_y + m.row_h * 3.5f);
    test_ui_frame(ui_diagram);
    ELI_ASSERT_EQ(e->hovered, 3);
    eli_io_add_mouse_pos_event(m.plot_x + 20.0f, m.axis_y + 30.0f);
    test_ui_frame(ui_diagram);
    ELI_ASSERT_EQ(e->hovered, -1);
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
    const char *cases[2] = { k_timeline, k_gantt };
    for (int k = 0; k < 2; k++) {
        g_text = cases[k];
        eli_io_add_mouse_pos_event(200.0f, 80.0f);
        test_ui_frames(ui_diagram, 50);
        long before = g_calls;
        test_ui_frames(ui_diagram, 100);
        ELI_ASSERT_EQ(g_calls - before, 0);
    }
    test_ui_teardown(ctx);
    eli_set_allocator_functions(NULL, NULL, NULL);
}

ELI_TEST(fuzz_mutations_never_crash) {
    eli_context *ctx = test_ui_setup();
    const char *seeds[2] = { k_timeline, k_gantt };
    static const char alphabet[] = ":,-0123456789 \ndwafter ";
    char buf[700];
    unsigned seed = 4242u;
    int ok = 0, errored = 0;
    for (int it = 0; it < 6000; it++) {
        const char *src = seeds[it % 2];
        int len = (int)strlen(src);
        memcpy(buf, src, (size_t)len);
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
            continue;
        }
        ok++;
        if (g_entry.kind == ELI_DIAGRAM__KIND_GANTT) {
            ELI_ASSERT_GT(g_entry.gantt.last_day, g_entry.gantt.first_day);
            eli_diagram__gantt_geom m = eli_diagram__gantt_layout(g_entry.text, &g_entry.gantt,
                                                                  eli_make_vec2(0, 0), 600.0f);
            ELI_ASSERT_GT(m.height, 0.0f);
        }
    }
    ELI_ASSERT_GT(ok, 500);
    ELI_ASSERT_GT(errored, 500);
    eli_diagram__entry_free(&g_entry);
    test_ui_teardown(ctx);
}

ELI_TEST_MAIN()
