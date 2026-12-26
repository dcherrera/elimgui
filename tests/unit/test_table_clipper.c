/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file test_table_clipper.c
 * @brief The list clipper inside a table body, on 1,316 rows: only the rows in view are
 *        submitted, each at its own place (row k at body top + k * row height, under the
 *        scroll), the scroll range, the table's height and the row index (striping) count
 *        every row, and the frozen header stays pinned. Both a SCROLL_Y table with an outer height (a child) and a
 *        table that grows in its window (the window scrolls).
 *
 * @status Table body through the list clipper.
 * @issues None
 * @todo None
 */
#include "eli_test.h"

#include <eli/widgets/eli_table.h>
#include <eli/widgets/eli_widgets.h>
#include <eli/util/eli_list_clipper.h>
#include <eli/font/eli_font.h>

#include <string.h>

#define TEST_DT  (1.0f / 60.0f)
#define ROWS     1316
#define ROW_H    32.0f
#define TABLE_H  400.0f
#define WIN_H    600.0f

static eli_font_atlas *g_atlas = NULL;

/* What one frame of the scene saw. */
typedef struct {
    int n_submitted;          /* body rows drawn */
    int first, last;          /* the first and last row index drawn */
    float first_top;          /* row `first`'s layout top */
    int first_row_index;      /* eli_table_get_row_index() there (the header is row 0) */
    float body_top;           /* where row 0 starts at scroll 0 (row 0 drawn) */
    float header_y;
    float scroll_y, scroll_max;
    float before_y, after_y;  /* the host cursor around the table */
    bool row_clicked[ROWS];
} scene_seen;

static scene_seen g_seen;
static float g_set_scroll = -1.0f;
static float g_outer_h = TABLE_H;   /* 0: the table grows in its window */

static eli_context *setup(void)
{
    eli_context *ctx = eli_create_context();
    ctx->io.delta_time = TEST_DT;
    ctx->io.display_size = eli_make_vec2(1024.0f, 768.0f);
    g_atlas = eli_font_atlas_create();
    eli_font *f = eli_font_atlas_add_font_default(g_atlas, NULL);
    eli_font_atlas_build(g_atlas);
    eli_push_font(f);
    g_set_scroll = -1.0f;
    g_outer_h = TABLE_H;
    return ctx;
}

static void teardown(eli_context *ctx)
{
    eli_table_shutdown();
    eli_destroy_context(ctx);
    eli_font_atlas_destroy(g_atlas);
    g_atlas = NULL;
}

static void frame(void)
{
    memset(&g_seen, 0, sizeof(g_seen));
    g_seen.first = -1;
    eli_new_frame();
    eli_input_update_begin_frame();
    eli_window_new_frame();
    eli_table_new_frame();
    eli_set_next_window_pos(eli_make_vec2(0.0f, 0.0f), 0, eli_make_vec2(0.0f, 0.0f));
    eli_set_next_window_size(eli_make_vec2(500.0f, WIN_H), 0);
    eli_begin("W", NULL, ELI_WINDOW_NO_DECORATION | ELI_WINDOW_NO_MOVE);
    bool child = g_outer_h > 0.0f;
    if (!child && g_set_scroll >= 0.0f)
        eli_set_scroll_y(g_set_scroll);
    g_seen.before_y = eli_get_cursor_screen_pos().y;
    if (eli_begin_table_ex("clip", 2, ELI_TABLE_SCROLL_Y | ELI_TABLE_ROW_BG, eli_make_vec2(0.0f, g_outer_h), 0.0f)) {
        eli_table_setup_column("Name", ELI_TABLE_COLUMN_NONE, 0.0f, 1);
        eli_table_setup_column("Value", ELI_TABLE_COLUMN_NONE, 0.0f, 2);
        eli_table_setup_scroll_freeze(0, 1);
        eli_table_headers_row();
        g_seen.header_y = eli_get_item_rect().y;
        if (child && g_set_scroll >= 0.0f)
            eli_set_scroll_y(g_set_scroll);
        g_seen.scroll_y = eli_get_scroll_y();
        g_seen.scroll_max = eli_get_scroll_max_y();
        eli_list_clipper clipper;
        eli_list_clipper_begin(&clipper, ROWS, ROW_H);
        while (eli_list_clipper_step(&clipper)) {
            for (int r = clipper.display_start; r < clipper.display_end; r++) {
                eli_table_next_row_ex(ELI_TABLE_ROW_NONE, ROW_H);
                eli_table_set_column_index(0);
                float top = eli_get_cursor_screen_pos().y;
                if (g_seen.first < 0) {
                    g_seen.first = r;
                    g_seen.first_top = top;
                    g_seen.first_row_index = eli_table_get_row_index();
                }
                if (r == 0)
                    g_seen.body_top = top;
                g_seen.last = r;
                g_seen.n_submitted++;
                eli_push_id_int(r);
                g_seen.row_clicked[r] = eli_invisible_button("##row", eli_make_vec2(200.0f, ROW_H - 8.0f), 0);
                eli_pop_id();
                eli_table_set_column_index(1);
                eli_text("%d", r);
            }
        }
        eli_list_clipper_end(&clipper);
        eli_end_table();
    }
    g_seen.after_y = eli_get_cursor_screen_pos().y;
    if (!child) {
        g_seen.scroll_y = eli_get_scroll_y();
        g_seen.scroll_max = eli_get_scroll_max_y();
    }
    eli_end();
    eli_window_render();
    eli_render();
    eli_input_update_end_frame();
}

static void scroll_to(float y)
{
    g_set_scroll = y;
    frame();
    g_set_scroll = -1.0f;
    frame();
}

ELI_TEST(child_table_submits_only_the_rows_in_view) {
    eli_context *ctx = setup();
    frame();
    frame();
    ELI_ASSERT_EQ(g_seen.first, 0);
    ELI_ASSERT_LE(g_seen.n_submitted, (int)(TABLE_H / ROW_H) + 3);
    ELI_ASSERT_GT(g_seen.scroll_max, (float)ROWS * ROW_H - TABLE_H - 1.0f);   /* every row counts */
    float spacing = ctx->style.item_spacing.y;
    ELI_ASSERT_FLT_NEAR(g_seen.after_y - g_seen.before_y, TABLE_H + spacing, 0.5f);
    teardown(ctx);
}

ELI_TEST(child_table_scrolled_draws_the_rows_there_in_their_place) {
    eli_context *ctx = setup();
    frame();
    frame();
    float body_top = g_seen.body_top, header_y = g_seen.header_y;
    float to = ROW_H * 700.0f;
    scroll_to(to);
    ELI_ASSERT_FLT_NEAR(g_seen.scroll_y, to, 0.5f);
    ELI_ASSERT_LE(g_seen.n_submitted, (int)(TABLE_H / ROW_H) + 3);
    ELI_ASSERT_GE(g_seen.first, 690);
    ELI_ASSERT_LE(g_seen.first, 700);
    ELI_ASSERT_GE(g_seen.last, 700 + (int)(TABLE_H / ROW_H) - 2);
    /* row k sits at body top + k * ROW_H, under the scroll */
    ELI_ASSERT_FLT_NEAR(g_seen.first_top, body_top + (float)g_seen.first * ROW_H - to, 0.5f);
    ELI_ASSERT_FLT_NEAR(g_seen.header_y, header_y, 0.01f);   /* the header stays pinned */
    ELI_ASSERT_EQ(g_seen.first_row_index, g_seen.first + 1);   /* skipped rows count: striping holds */
    teardown(ctx);
}

ELI_TEST(child_table_scrolled_to_the_end_reaches_the_last_row) {
    eli_context *ctx = setup();
    frame();
    frame();
    scroll_to(1.0e7f);
    frame();
    ELI_ASSERT_EQ(g_seen.last, ROWS - 1);
    ELI_ASSERT_LE(g_seen.n_submitted, (int)(TABLE_H / ROW_H) + 3);
    teardown(ctx);
}

ELI_TEST(a_click_reaches_the_clipped_row_under_the_pointer) {
    eli_context *ctx = setup();
    frame();
    frame();
    float body_top = g_seen.body_top, to = ROW_H * 500.0f;
    scroll_to(to);
    float y = body_top + 503.0f * ROW_H - to + ROW_H * 0.5f;   /* row 503's middle */
    eli_io_add_mouse_pos_event(40.0f, y);
    frame();
    eli_io_add_mouse_button_event(ELI_MOUSE_BUTTON_LEFT, true);
    frame();
    eli_io_add_mouse_button_event(ELI_MOUSE_BUTTON_LEFT, false);
    frame();
    ELI_ASSERT_TRUE(g_seen.row_clicked[503]);
    ELI_ASSERT_FALSE(g_seen.row_clicked[502]);
    ELI_ASSERT_FALSE(g_seen.row_clicked[504]);
    teardown(ctx);
}

ELI_TEST(window_table_is_as_tall_as_every_row) {
    eli_context *ctx = setup();
    g_outer_h = 0.0f;
    frame();
    frame();
    ELI_ASSERT_LE(g_seen.n_submitted, (int)(WIN_H / ROW_H) + 3);
    ELI_ASSERT_GT(g_seen.after_y - g_seen.before_y, (float)ROWS * ROW_H);   /* header + every row */
    float body_top = g_seen.body_top, to = ROW_H * 900.0f;
    scroll_to(to);
    ELI_ASSERT_GE(g_seen.first, 880);
    ELI_ASSERT_LE(g_seen.first, 900);
    ELI_ASSERT_FLT_NEAR(g_seen.first_top, body_top + (float)g_seen.first * ROW_H - to, 0.5f);
    ELI_ASSERT_LE(g_seen.n_submitted, (int)(WIN_H / ROW_H) + 3);
    (void)ctx;
    teardown(ctx);
}

ELI_TEST_MAIN()
