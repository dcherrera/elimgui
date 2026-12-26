/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file test_touch.c
 * @brief The touch recognizer (spec §10, D9; NativePlatformPlan F1/F2) driven by
 *        synthetic finger events: tap = click on release, long-press = right
 *        click, 1-finger pan scrolls without clicking, pan on a slider drags,
 *        2 fingers = wheel + pinch, cancel releases without a click.
 *
 * @status In use.
 * @issues None
 * @todo None
 */
#include "eli_test.h"
#include "eli_test_ui.h"

static int g_pressed;          /* "Item 3" presses */
static int g_any_pressed;      /* presses of any item */
static bool g_left_seen;       /* left was down in some frame */
static int g_right_clicks;
static float g_scroll_y;
static float g_slider = 0.5f;
static eli_vec2 g_item3;       /* centre of "Item 3" */
static eli_vec2 g_slider_at;   /* centre of the slider */
static float g_pinch_product = 1.0f;
static float g_wheel_sum;
static bool g_with_slider;

/** A 300x200 window with a slider (optional) and 40 buttons: taller than the window. */
static void ui_list(void)
{
    eli_io *io = eli_get_io();
    g_left_seen = g_left_seen || io->mouse_down[ELI_MOUSE_BUTTON_LEFT];
    if (io->mouse_clicked[ELI_MOUSE_BUTTON_RIGHT])
        g_right_clicks++;
    g_pinch_product *= io->pinch_scale;
    g_wheel_sum += io->mouse_wheel;
    eli_set_next_window_pos(eli_make_vec2(0, 0), ELI_COND_ALWAYS, eli_make_vec2(0, 0));
    eli_set_next_window_size(eli_make_vec2(300, 200), ELI_COND_ALWAYS);
    if (eli_begin("List", NULL, ELI_WINDOW_NO_TITLEBAR)) {
        if (g_with_slider) {
            eli_slider_float("Slider", &g_slider, 0.0f, 1.0f, "%.2f", 0);
            eli_vec2 mn = eli_get_item_rect_min(), mx = eli_get_item_rect_max();
            g_slider_at = eli_make_vec2((mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f);
        }
        for (int i = 0; i < 40; i++) {
            char label[16];
            snprintf(label, sizeof(label), "Item %d", i);
            bool pressed = eli_button(label);
            if (pressed)
                g_any_pressed++;
            if (i == 3) {
                eli_vec2 mn = eli_get_item_rect_min(), mx = eli_get_item_rect_max();
                g_item3 = eli_make_vec2((mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f);
                if (pressed)
                    g_pressed++;
            }
        }
        g_scroll_y = eli_get_scroll_y();
    }
    eli_end();
}

static eli_context *setup(bool with_slider)
{
    g_pressed = g_any_pressed = g_right_clicks = 0;
    g_left_seen = false;
    g_slider = 0.5f;
    g_pinch_product = 1.0f;
    g_wheel_sum = 0.0f;
    g_with_slider = with_slider;
    eli_context *ctx = test_ui_setup();
    test_ui_frames(ui_list, 3);
    return ctx;
}

/** Move finger `id` from `a` by (dx, dy) in `steps` frames. */
static void drag_finger(uint64_t id, eli_vec2 a, float dx, float dy, int steps)
{
    for (int s = 1; s <= steps; s++) {
        float t = (float)s / (float)steps;
        eli_io_add_touch_event(id, ELI_TOUCH_MOVE, a.x + dx * t, a.y + dy * t);
        test_ui_frame(ui_list);
    }
}

ELI_TEST(tap_clicks_on_release) {
    eli_context *ctx = setup(false);
    eli_io_add_touch_event(1, ELI_TOUCH_DOWN, g_item3.x, g_item3.y);
    test_ui_frames(ui_list, 3);
    ELI_ASSERT_EQ(ctx->io.mouse_source, ELI_MOUSE_SOURCE_TOUCH);
    ELI_ASSERT_EQ(ctx->io.touch_active_count, 1);
    ELI_ASSERT_FALSE(g_left_seen);                 /* left is deferred while held */
    ELI_ASSERT_EQ(g_pressed, 0);
    eli_io_add_touch_event(1, ELI_TOUCH_UP, g_item3.x, g_item3.y);
    test_ui_frames(ui_list, 4);
    ELI_ASSERT_EQ(g_pressed, 1);
    ELI_ASSERT_EQ(g_any_pressed, 1);
    ELI_ASSERT_FALSE(eli_mouse_pos_is_valid(ctx->io.mouse_pos));   /* no lingering hover */
    ELI_ASSERT_EQ(ctx->io.touch_active_count, 0);
    test_ui_teardown(ctx);
}

ELI_TEST(tap_landing_in_one_frame_still_clicks) {
    eli_context *ctx = setup(false);
    eli_io_add_touch_event(1, ELI_TOUCH_DOWN, g_item3.x, g_item3.y);
    eli_io_add_touch_event(1, ELI_TOUCH_UP, g_item3.x, g_item3.y);
    test_ui_frames(ui_list, 5);
    ELI_ASSERT_EQ(g_pressed, 1);
    test_ui_teardown(ctx);
}

ELI_TEST(long_press_is_a_right_click_not_a_left_click) {
    eli_context *ctx = setup(false);
    eli_io_add_touch_event(1, ELI_TOUCH_DOWN, g_item3.x, g_item3.y);
    test_ui_frames(ui_list, 4);                    /* input settled */
    float t = eli_get_redraw_timeout();            /* the loop is woken for the timer */
    ELI_ASSERT_TRUE(t > 0.0f && t <= 0.5f);
    test_ui_frames(ui_list, 40);                   /* 0.73 s held still */
    ELI_ASSERT_EQ(g_right_clicks, 1);
    eli_io_add_touch_event(1, ELI_TOUCH_UP, g_item3.x, g_item3.y);
    test_ui_frames(ui_list, 4);
    ELI_ASSERT_EQ(g_pressed, 0);
    ELI_ASSERT_FALSE(g_left_seen);
    ELI_ASSERT_EQ(g_right_clicks, 1);
    test_ui_teardown(ctx);
}

ELI_TEST(small_wobble_is_still_a_tap) {
    eli_context *ctx = setup(false);
    eli_io_add_touch_event(1, ELI_TOUCH_DOWN, g_item3.x, g_item3.y);
    test_ui_frame(ui_list);
    drag_finger(1, g_item3, 3.0f, 4.0f, 2);        /* 5 pt < the 8 pt threshold */
    eli_io_add_touch_event(1, ELI_TOUCH_UP, g_item3.x + 3.0f, g_item3.y + 4.0f);
    test_ui_frames(ui_list, 4);
    ELI_ASSERT_EQ(g_pressed, 1);
    test_ui_teardown(ctx);
}

ELI_TEST(one_finger_pan_scrolls_without_clicking) {
    eli_context *ctx = setup(false);
    ELI_ASSERT_FLT_NEAR(g_scroll_y, 0.0f, 0.001f);
    eli_io_add_touch_event(1, ELI_TOUCH_DOWN, g_item3.x, g_item3.y);
    test_ui_frame(ui_list);
    drag_finger(1, g_item3, 0.0f, -100.0f, 5);     /* finger up: content follows it up */
    ELI_ASSERT_TRUE(ctx->io.touch_panning);
    eli_io_add_touch_event(1, ELI_TOUCH_UP, g_item3.x, g_item3.y - 100.0f);
    test_ui_frames(ui_list, 3);
    ELI_ASSERT_FLT_NEAR(g_scroll_y, 100.0f, 0.01f);
    ELI_ASSERT_FALSE(g_left_seen);
    ELI_ASSERT_EQ(g_any_pressed, 0);
    ELI_ASSERT_FALSE(ctx->io.touch_panning);
    test_ui_teardown(ctx);
}

ELI_TEST(pan_with_pan_scroll_off_is_a_mouse_drag) {
    eli_context *ctx = setup(false);
    ctx->io.touch_pan_scroll = false;
    eli_io_add_touch_event(1, ELI_TOUCH_DOWN, g_item3.x, g_item3.y);
    test_ui_frame(ui_list);
    drag_finger(1, g_item3, 0.0f, -100.0f, 5);
    ELI_ASSERT_TRUE(g_left_seen);
    eli_io_add_touch_event(1, ELI_TOUCH_UP, g_item3.x, g_item3.y - 100.0f);
    test_ui_frames(ui_list, 3);
    ELI_ASSERT_FLT_NEAR(g_scroll_y, 0.0f, 0.001f);
    test_ui_teardown(ctx);
}

ELI_TEST(pan_on_a_slider_drags_it) {
    eli_context *ctx = setup(true);
    eli_io_add_touch_event(1, ELI_TOUCH_DOWN, g_slider_at.x, g_slider_at.y);
    test_ui_frame(ui_list);
    drag_finger(1, g_slider_at, -80.0f, 0.0f, 4);
    eli_io_add_touch_event(1, ELI_TOUCH_UP, g_slider_at.x - 80.0f, g_slider_at.y);
    test_ui_frames(ui_list, 3);
    ELI_ASSERT_TRUE(g_slider < 0.4f);
    ELI_ASSERT_FLT_NEAR(g_scroll_y, 0.0f, 0.001f);
    test_ui_teardown(ctx);
}

ELI_TEST(fast_press_and_move_waits_for_the_hover_frame) {
    eli_context *ctx = setup(true);
    /* Down and a long move before any frame: the slider has not been seen under
     * the finger yet, so the move waits a frame and is then a drag, not a pan. */
    eli_io_add_touch_event(1, ELI_TOUCH_DOWN, g_slider_at.x, g_slider_at.y);
    eli_io_add_touch_event(1, ELI_TOUCH_MOVE, g_slider_at.x - 80.0f, g_slider_at.y);
    eli_io_add_touch_event(1, ELI_TOUCH_UP, g_slider_at.x - 80.0f, g_slider_at.y);
    test_ui_frames(ui_list, 6);
    ELI_ASSERT_TRUE(g_slider < 0.4f);
    ELI_ASSERT_FLT_NEAR(g_scroll_y, 0.0f, 0.001f);
    test_ui_teardown(ctx);
}

ELI_TEST(two_fingers_scroll_as_a_wheel) {
    eli_context *ctx = setup(false);
    eli_vec2 a = eli_make_vec2(100, 100), b = eli_make_vec2(140, 100);
    eli_io_add_touch_event(1, ELI_TOUCH_DOWN, a.x, a.y);
    eli_io_add_touch_event(2, ELI_TOUCH_DOWN, b.x, b.y);
    test_ui_frame(ui_list);
    for (int s = 1; s <= 5; s++) {
        eli_io_add_touch_event(1, ELI_TOUCH_MOVE, a.x, a.y - 13.0f * (float)s);
        eli_io_add_touch_event(2, ELI_TOUCH_MOVE, b.x, b.y - 13.0f * (float)s);
        test_ui_frame(ui_list);
    }
    ELI_ASSERT_EQ(ctx->io.touch_active_count, 2);
    eli_io_add_touch_event(1, ELI_TOUCH_UP, a.x, a.y - 65.0f);
    eli_io_add_touch_event(2, ELI_TOUCH_UP, b.x, b.y - 65.0f);
    test_ui_frames(ui_list, 3);
    ELI_ASSERT_FLT_NEAR(g_wheel_sum, -1.0f, 0.001f);   /* 65 pt = one notch, content up */
    ELI_ASSERT_TRUE(g_scroll_y > 0.0f);
    ELI_ASSERT_FALSE(g_left_seen);
    ELI_ASSERT_EQ(g_any_pressed, 0);
    test_ui_teardown(ctx);
}

ELI_TEST(pinch_reports_the_distance_ratio) {
    eli_context *ctx = setup(false);
    eli_io_add_touch_event(1, ELI_TOUCH_DOWN, 100, 100);
    eli_io_add_touch_event(2, ELI_TOUCH_DOWN, 200, 100);
    test_ui_frame(ui_list);
    for (int s = 1; s <= 4; s++) {                 /* spread 100 -> 200 around x = 150 */
        eli_io_add_touch_event(1, ELI_TOUCH_MOVE, 100.0f - 12.5f * (float)s, 100);
        eli_io_add_touch_event(2, ELI_TOUCH_MOVE, 200.0f + 12.5f * (float)s, 100);
        test_ui_frame(ui_list);
    }
    ELI_ASSERT_FLT_NEAR(g_pinch_product, 2.0f, 0.001f);
    ELI_ASSERT_FLT_NEAR(ctx->io.pinch_center.x, 150.0f, 0.001f);
    ELI_ASSERT_FLT_NEAR(g_wheel_sum, 0.0f, 0.001f);   /* centroid still: no wheel */
    test_ui_frame(ui_list);
    ELI_ASSERT_FLT_NEAR(ctx->io.pinch_scale, 1.0f, 0.0001f);   /* per frame */
    eli_io_add_touch_event(1, ELI_TOUCH_UP, 50, 100);
    eli_io_add_touch_event(2, ELI_TOUCH_UP, 250, 100);
    test_ui_frames(ui_list, 2);
    test_ui_teardown(ctx);
}

ELI_TEST(second_finger_cancels_the_pending_tap) {
    eli_context *ctx = setup(false);
    eli_io_add_touch_event(1, ELI_TOUCH_DOWN, g_item3.x, g_item3.y);
    test_ui_frame(ui_list);
    eli_io_add_touch_event(2, ELI_TOUCH_DOWN, g_item3.x + 30.0f, g_item3.y);
    test_ui_frame(ui_list);
    eli_io_add_touch_event(2, ELI_TOUCH_UP, g_item3.x + 30.0f, g_item3.y);
    test_ui_frame(ui_list);
    eli_io_add_touch_event(1, ELI_TOUCH_UP, g_item3.x, g_item3.y);
    test_ui_frames(ui_list, 3);
    ELI_ASSERT_EQ(g_any_pressed, 0);
    ELI_ASSERT_FALSE(g_left_seen);
    test_ui_teardown(ctx);
}

ELI_TEST(cancel_releases_without_a_click) {
    eli_context *ctx = setup(false);
    eli_io_add_touch_event(1, ELI_TOUCH_DOWN, g_item3.x, g_item3.y);
    test_ui_frame(ui_list);
    eli_io_add_touch_event(1, ELI_TOUCH_CANCEL, g_item3.x, g_item3.y);
    test_ui_frames(ui_list, 3);
    ELI_ASSERT_EQ(g_any_pressed, 0);
    ELI_ASSERT_FALSE(g_left_seen);
    ELI_ASSERT_FALSE(eli_mouse_pos_is_valid(ctx->io.mouse_pos));
    ELI_ASSERT_EQ(ctx->io.touch_active_count, 0);
    test_ui_teardown(ctx);
}

ELI_TEST(mouse_events_are_untouched) {
    eli_context *ctx = setup(false);
    test_ui_click(ui_list, g_item3);
    ELI_ASSERT_EQ(g_pressed, 1);
    ELI_ASSERT_EQ(ctx->io.mouse_source, ELI_MOUSE_SOURCE_MOUSE);
    ELI_ASSERT_EQ(ctx->io.touch_active_count, 0);
    ELI_ASSERT_FLT_NEAR(ctx->io.pinch_scale, 1.0f, 0.0001f);
    test_ui_teardown(ctx);
}

ELI_TEST(mouse_source_is_queued_only_on_change) {
    eli_context *ctx = setup(false);
    eli_io_add_mouse_source_event(ELI_MOUSE_SOURCE_MOUSE);      /* already the source */
    ELI_ASSERT_EQ(ctx->io.input_events_count, 0);
    eli_io_add_mouse_source_event(ELI_MOUSE_SOURCE_PEN);
    eli_io_add_mouse_pos_event(10, 10);
    eli_io_add_mouse_source_event(ELI_MOUSE_SOURCE_PEN);
    eli_io_add_mouse_pos_event(12, 10);                          /* coalesces */
    ELI_ASSERT_EQ(ctx->io.input_events_count, 2);
    test_ui_frame(ui_list);
    ELI_ASSERT_EQ(ctx->io.mouse_source, ELI_MOUSE_SOURCE_PEN);
    test_ui_teardown(ctx);
}

ELI_TEST(trackpad_pinch_event_is_reported) {
    eli_context *ctx = setup(false);
    eli_io_add_pinch_event(1.25f, 40, 50);
    eli_io_add_pinch_event(1.20f, 40, 50);
    test_ui_frame(ui_list);
    ELI_ASSERT_FLT_NEAR(g_pinch_product, 1.5f, 0.0001f);
    ELI_ASSERT_FLT_NEAR(ctx->io.pinch_center.y, 50.0f, 0.0001f);
    test_ui_teardown(ctx);
}

ELI_TEST_MAIN()
