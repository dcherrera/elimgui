/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file test_table_scroll_freeze.c
 * @brief Tables under ELI_TABLE_SCROLL_Y with an outer height: the rows scroll in a child
 *        window of that height, the host cursor advances past the child only, and the rows
 *        frozen by eli_table_setup_scroll_freeze(0, 1) stay pinned at its top whatever the
 *        scroll: the header keeps its place, a body row scrolled under it is clipped below
 *        it, and a click there sorts instead of reaching the row. Without a freeze the
 *        header scrolls away with the rows; without an outer height nothing changes.
 *
 * @status Table pinned header (scroll freeze, rows).
 * @issues None
 * @todo None
 */
#include "eli_test.h"

#include <eli/widgets/eli_table.h>
#include <eli/widgets/eli_widgets.h>
#include <eli/font/eli_font.h>

#include <string.h>

#define TEST_DT  (1.0f / 60.0f)
#define ROWS     30
#define ROW_H    20.0f
#define TABLE_H  120.0f

static eli_font_atlas *g_atlas = NULL;

/* What one frame of the scene saw. */
typedef struct {
    eli_rect header;          /* the first header cell */
    float row0_top;           /* body row 0's layout top */
    float row0_clip_top;      /* its cell's clip top */
    float after_y;            /* the host cursor after the table */
    float before_y;           /* ... before it */
    float scroll_max;         /* the child's */
    bool row_clicked[ROWS];
    int sort_count;
} scene_seen;

static scene_seen g_seen;
static float g_set_scroll = -1.0f;   /* >= 0: the scene scrolls the child to it */
static bool g_freeze = true;
static float g_outer_h = TABLE_H;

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
    g_freeze = true;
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

/** One frame: a 500 x 400 window, a sortable two-column table of ROWS rows. */
static void frame(void)
{
    memset(&g_seen, 0, sizeof(g_seen));
    eli_new_frame();
    eli_input_update_begin_frame();
    eli_window_new_frame();
    eli_table_new_frame();
    eli_set_next_window_pos(eli_make_vec2(0.0f, 0.0f), 0, eli_make_vec2(0.0f, 0.0f));
    eli_set_next_window_size(eli_make_vec2(500.0f, 400.0f), 0);
    eli_begin("W", NULL, ELI_WINDOW_NO_DECORATION | ELI_WINDOW_NO_MOVE);
    g_seen.before_y = eli_get_cursor_screen_pos().y;
    if (eli_begin_table_ex("pin", 2, ELI_TABLE_SCROLL_Y | ELI_TABLE_SORTABLE | ELI_TABLE_ROW_BG,
                           eli_make_vec2(0.0f, g_outer_h), 0.0f)) {
        eli_table_setup_column("Name", ELI_TABLE_COLUMN_NONE, 0.0f, 1);
        eli_table_setup_column("Value", ELI_TABLE_COLUMN_NONE, 0.0f, 2);
        if (g_freeze)
            eli_table_setup_scroll_freeze(0, 1);
        eli_table_next_row_ex(ELI_TABLE_ROW_HEADERS, 0.0f);
        eli_table_set_column_index(0);
        eli_table_header("Name");
        g_seen.header = eli_get_item_rect();
        eli_table_set_column_index(1);
        eli_table_header("Value");
        eli_table_sort_specs *specs = eli_table_get_sort_specs();
        g_seen.sort_count = specs ? specs->specs_count : -1;
        for (int r = 0; r < ROWS; r++) {
            eli_table_next_row_ex(ELI_TABLE_ROW_NONE, ROW_H);
            eli_table_set_column_index(0);
            if (r == 0) {
                g_seen.row0_top = eli_get_cursor_screen_pos().y;
                g_seen.row0_clip_top = eli_draw_list_get_clip_rect_min(eli_get_window_draw_list()).y;
                g_seen.scroll_max = eli_get_scroll_max_y();
                if (g_set_scroll >= 0.0f)
                    eli_set_scroll_y(g_set_scroll);
            }
            eli_push_id_int(r);
            g_seen.row_clicked[r] = eli_invisible_button("##row", eli_make_vec2(200.0f, ROW_H - 4.0f), 0);
            eli_pop_id();
            eli_table_set_column_index(1);
            eli_text("%d", r);
        }
        eli_end_table();
    }
    g_seen.after_y = eli_get_cursor_screen_pos().y;
    eli_end();
    eli_window_render();
    eli_render();
    eli_input_update_end_frame();
}

/** Scroll the child to `y` (applied the frame after it is set), then draw once more. */
static void scroll_to(float y)
{
    g_set_scroll = y;
    frame();
    g_set_scroll = -1.0f;
    frame();
}

ELI_TEST(scroll_y_table_is_a_child_of_its_outer_height) {
    eli_context *ctx = setup();
    frame();
    frame();
    float spacing = ctx->style.item_spacing.y;
    ELI_ASSERT_FLT_NEAR(g_seen.after_y - g_seen.before_y, TABLE_H + spacing, 0.5f);
    ELI_ASSERT_GT(g_seen.scroll_max, (float)ROWS * ROW_H - TABLE_H - 1.0f);   /* the rows scroll */
    teardown(ctx);
}

ELI_TEST(frozen_header_stays_pinned_when_scrolled) {
    eli_context *ctx = setup();
    frame();
    frame();
    eli_rect at_top = g_seen.header;
    float row0_at_top = g_seen.row0_top;
    scroll_to(200.0f);
    ELI_ASSERT_FLT_NEAR(g_seen.header.y, at_top.y, 0.01f);           /* the header kept its place */
    ELI_ASSERT_FLT_NEAR(g_seen.row0_top, row0_at_top - 200.0f, 0.5f); /* the body scrolled */
    float header_bottom = at_top.y + at_top.h;
    ELI_ASSERT_GE(g_seen.row0_clip_top, header_bottom - 0.5f);       /* clipped below the header */
    teardown(ctx);
}

ELI_TEST(without_freeze_the_header_scrolls_away) {
    eli_context *ctx = setup();
    g_freeze = false;
    frame();
    frame();
    float top = g_seen.header.y;
    scroll_to(200.0f);
    ELI_ASSERT_FLT_NEAR(g_seen.header.y, top - 200.0f, 0.5f);
    teardown(ctx);
}

ELI_TEST(click_on_the_pinned_header_sorts_not_the_row_under_it) {
    eli_context *ctx = setup();
    frame();
    frame();
    scroll_to(ROW_H * 3.0f);   /* body rows now pass under the header */
    eli_rect h = g_seen.header;
    eli_vec2 c = eli_make_vec2(h.x + 20.0f, h.y + h.h * 0.5f);
    eli_io_add_mouse_pos_event(c.x, c.y);
    frame();
    eli_io_add_mouse_button_event(ELI_MOUSE_BUTTON_LEFT, true);
    frame();
    eli_io_add_mouse_button_event(ELI_MOUSE_BUTTON_LEFT, false);
    frame();
    bool any_row = false;
    for (int r = 0; r < ROWS; r++)
        any_row |= g_seen.row_clicked[r];
    frame();
    ELI_ASSERT_FALSE(any_row);
    ELI_ASSERT_EQ(g_seen.sort_count, 1);
    teardown(ctx);
}

ELI_TEST(no_outer_height_keeps_the_table_in_its_window) {
    eli_context *ctx = setup();
    g_outer_h = 0.0f;
    frame();
    frame();
    float spacing = ctx->style.item_spacing.y;
    ELI_ASSERT_GT(g_seen.after_y - g_seen.before_y, (float)ROWS * ROW_H - spacing);   /* full height */
    teardown(ctx);
}

ELI_TEST_MAIN()
