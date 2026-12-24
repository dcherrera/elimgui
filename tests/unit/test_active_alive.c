/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file test_active_alive.c
 * @brief An active item that is not drawn for a frame lets go (Dear ImGui's ActiveIdIsAlive). Argus Desktop
 *        12-23: a button pressed in a panel that was replaced before the release stayed the active item, and no
 *        other click in the app landed. Held items still drawn stay active; ids no item submits (resize grips,
 *        dock tabs and separators, a button behavior with its own id) stay active through eli_keep_alive_id.
 *
 * @status In use.
 * @issues None
 * @todo None
 */
#include "eli_test.h"
#include "eli_test_ui.h"

static int g_show_a;
static eli_id g_a_id;
static eli_rect g_a_rect, g_b_rect, g_c_rect;
static int g_b_pressed;
static int g_c_behavior;   /* draw a bare button behavior (no item) in window B */

static void at(const char *name, float x)
{
    eli_set_next_window_pos(eli_make_vec2(x, 0.0f), ELI_COND_ALWAYS, eli_make_vec2(0.0f, 0.0f));
    eli_set_next_window_size(eli_make_vec2(200.0f, 120.0f), ELI_COND_ALWAYS);
    eli_begin(name, NULL, ELI_WINDOW_NO_DECORATION | ELI_WINDOW_NO_MOVE);
}

static void ui(void)
{
    if (g_show_a) {
        at("A", 0.0f);
        eli_button("Hold");
        g_a_id = eli_get_item_id();
        g_a_rect = eli_get_item_rect();
        eli_end();
    }
    at("B", 300.0f);
    if (eli_button("Other"))
        g_b_pressed++;
    g_b_rect = eli_get_item_rect();
    if (g_c_behavior) {
        bool hovered = false, held = false;
        g_c_rect = eli_make_rect(320.0f, 80.0f, 40.0f, 20.0f);
        eli_button_behavior(g_c_rect, 4242u, &hovered, &held, ELI_BUTTON_NONE);
    }
    eli_end();
}

static eli_vec2 centre(eli_rect r)
{
    return eli_make_vec2(r.x + r.w * 0.5f, r.y + r.h * 0.5f);
}

static eli_context *setup(void)
{
    eli_context *ctx = test_ui_setup();
    g_show_a = 1;
    g_a_id = 0;
    g_b_pressed = 0;
    g_c_behavior = 0;
    test_ui_frames(ui, 2);   /* rects for the hover tests */
    return ctx;
}

static void press(eli_vec2 p)
{
    eli_io_add_mouse_pos_event(p.x, p.y);
    test_ui_frame(ui);
    eli_io_add_mouse_button_event(0, true);
    test_ui_frame(ui);
}

ELI_TEST(held_item_not_drawn_lets_go) {
    eli_context *ctx = setup();
    press(centre(g_a_rect));
    test_ui_frame(ui);
    ELI_ASSERT_NE(g_a_id, 0u);
    ELI_ASSERT_EQ(eli_get_active_id(), g_a_id);   /* held */
    g_show_a = 0;                                  /* its window is gone before the release */
    test_ui_frames(ui, 2);
    ELI_ASSERT_EQ(eli_get_active_id(), ELI_ID_NONE);
    eli_io_add_mouse_button_event(0, false);
    test_ui_frame(ui);
    test_ui_click(ui, centre(g_b_rect));          /* a click anywhere else lands */
    ELI_ASSERT_EQ(g_b_pressed, 1);
    test_ui_teardown(ctx);
}

ELI_TEST(held_item_still_drawn_stays_active) {
    eli_context *ctx = setup();
    press(centre(g_a_rect));
    for (int i = 0; i < 10; i++) {
        test_ui_frame(ui);
        ELI_ASSERT_EQ(eli_get_active_id(), g_a_id);
    }
    eli_io_add_mouse_button_event(0, false);
    test_ui_frame(ui);
    ELI_ASSERT_EQ(eli_get_active_id(), ELI_ID_NONE);
    test_ui_teardown(ctx);
}

ELI_TEST(button_behavior_without_an_item_stays_active) {
    eli_context *ctx = setup();
    g_c_behavior = 1;
    test_ui_frame(ui);
    press(centre(g_c_rect));
    for (int i = 0; i < 5; i++) {
        test_ui_frame(ui);
        ELI_ASSERT_EQ(eli_get_active_id(), 4242u);
    }
    g_c_behavior = 0;   /* no longer submitted: it lets go */
    test_ui_frames(ui, 2);
    ELI_ASSERT_EQ(eli_get_active_id(), ELI_ID_NONE);
    eli_io_add_mouse_button_event(0, false);
    test_ui_frame(ui);
    test_ui_teardown(ctx);
}

static int g_keep;
static void keep_ui(void)
{
    if (g_keep)
        eli_keep_alive_id(77u);
}

ELI_TEST(keep_alive_holds_an_id_no_item_submits) {
    eli_context *ctx = test_ui_setup();
    g_keep = 1;
    test_ui_frame(keep_ui);
    eli_set_active_id(77u);   /* as a resize grip or a dock tab does */
    for (int i = 0; i < 5; i++) {
        test_ui_frame(keep_ui);
        ELI_ASSERT_EQ(eli_get_active_id(), 77u);
    }
    g_keep = 0;
    test_ui_frames(keep_ui, 2);
    ELI_ASSERT_EQ(eli_get_active_id(), ELI_ID_NONE);
    test_ui_teardown(ctx);
}

ELI_TEST_MAIN()
