/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file test_sdl3_input.c
 * @brief The SDL3 platform backend's touch, pen and text-input wiring
 *        (NativePlatformPlan F3/F4), headless: SDL's dummy video driver and a
 *        hidden window, events built by hand and fed to
 *        eli_sdl3_platform_process_event. Run by `./build.sh sdl3-test`.
 *
 * Covers what a desktop must keep (text input on from init, no driver installed,
 * trackpad-style touches and SDL's touch-made mouse events ignored) and the
 * driver's SDL calls (start with the field, caret area, stop when it lets go).
 * A real touch screen (SDL_TOUCH_DEVICE_DIRECT) cannot be faked through SDL's
 * public API; the recognizer itself is covered by tests/unit/test_touch.c.
 *
 * @status In use.
 * @issues None
 * @todo None
 */
#include "eli_test.h"
#include "eli_test_ui.h"

#include <sdl3/eli_sdl3_platform.h>

static SDL_Window *g_window;

static eli_context *setup(void)
{
    eli_context *ctx = test_ui_setup();
    ELI_ASSERT_TRUE(eli_sdl3_platform_init(g_window));
    return ctx;
}

static void teardown(eli_context *ctx)
{
    eli_sdl3_platform_shutdown();
    test_ui_teardown(ctx);
}

static SDL_Event mouse_motion(SDL_MouseID which, float x, float y)
{
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.windowID = SDL_GetWindowID(g_window);
    e.motion.which = which;
    e.motion.x = x;
    e.motion.y = y;
    return e;
}

ELI_TEST(desktop_keeps_text_input_on_and_no_driver) {
    eli_context *ctx = setup();
    ELI_ASSERT_FALSE(SDL_HasScreenKeyboardSupport());
    ELI_ASSERT_TRUE(SDL_TextInputActive(g_window));
    ELI_ASSERT_TRUE(ctx->io.platform_set_text_input_fn == NULL);
    test_ui_frames(NULL, 2);                       /* nothing wants text: still on */
    ELI_ASSERT_TRUE(SDL_TextInputActive(g_window));
    teardown(ctx);
}

ELI_TEST(touch_made_mouse_events_are_dropped) {
    eli_context *ctx = setup();
    SDL_Event e = mouse_motion(SDL_TOUCH_MOUSEID, 10, 10);
    ELI_ASSERT_FALSE(eli_sdl3_platform_process_event(&e));
    ELI_ASSERT_EQ(ctx->io.input_events_count, 0);
    e = mouse_motion(0, 10, 10);
    ELI_ASSERT_TRUE(eli_sdl3_platform_process_event(&e));
    ELI_ASSERT_EQ(ctx->io.input_events_count, 1);  /* a mouse move, no source event */
    teardown(ctx);
}

ELI_TEST(pen_drives_the_mouse_as_pen) {
    eli_context *ctx = setup();
    SDL_Event e = mouse_motion(SDL_PEN_MOUSEID, 20, 30);
    ELI_ASSERT_TRUE(eli_sdl3_platform_process_event(&e));
    test_ui_frame(NULL);
    ELI_ASSERT_EQ(ctx->io.mouse_source, ELI_MOUSE_SOURCE_PEN);
    ELI_ASSERT_FLT_NEAR(ctx->io.mouse_pos.x, 20.0f, 0.001f);
    e = mouse_motion(0, 21, 30);
    ELI_ASSERT_TRUE(eli_sdl3_platform_process_event(&e));
    test_ui_frame(NULL);
    ELI_ASSERT_EQ(ctx->io.mouse_source, ELI_MOUSE_SOURCE_MOUSE);
    teardown(ctx);
}

ELI_TEST(indirect_touches_are_ignored) {
    eli_context *ctx = setup();
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_FINGER_DOWN;
    e.tfinger.touchID = 12345;                     /* not a direct touch screen */
    e.tfinger.fingerID = 1;
    e.tfinger.x = 0.5f;
    e.tfinger.y = 0.5f;
    ELI_ASSERT_FALSE(eli_sdl3_platform_process_event(&e));
    e.tfinger.touchID = SDL_PEN_TOUCHID;           /* SDL's touches made from a pen */
    ELI_ASSERT_FALSE(eli_sdl3_platform_process_event(&e));
    ELI_ASSERT_EQ(ctx->io.input_events_count, 0);
    teardown(ctx);
}

ELI_TEST(driver_starts_with_the_field_and_stops_after) {
    eli_context *ctx = setup();
    ctx->io.platform_set_text_input_fn = eli_sdl3_platform_text_input;   /* opt in, as a phone */
    SDL_StopTextInput(g_window);
    eli_text_input_data d;
    SDL_zero(d);
    d.want = true;
    d.show_screen_keyboard = true;
    d.rect = eli_make_rect(40.2f, 50.0f, 1.0f, 13.0f);
    d.flags = ELI_TEXT_INPUT_TYPE_TEXT | ELI_TEXT_INPUT_NO_AUTOCORRECT;
    eli_sdl3_platform_text_input(NULL, &d);
    ELI_ASSERT_TRUE(SDL_TextInputActive(g_window));
    SDL_Rect r;
    int cursor = -1;
    ELI_ASSERT_TRUE(SDL_GetTextInputArea(g_window, &r, &cursor));
    ELI_ASSERT_EQ(r.x, 40);
    ELI_ASSERT_EQ(r.y, 50);
    ELI_ASSERT_EQ(r.w, 1);
    ELI_ASSERT_EQ(r.h, 13);
    d.rect.y = 70.0f;                              /* caret moves: area follows */
    eli_sdl3_platform_text_input(NULL, &d);
    ELI_ASSERT_TRUE(SDL_GetTextInputArea(g_window, &r, &cursor));
    ELI_ASSERT_EQ(r.y, 70);
    SDL_zero(d);                                   /* the field let go */
    eli_sdl3_platform_text_input(NULL, &d);
    ELI_ASSERT_FALSE(SDL_TextInputActive(g_window));
    teardown(ctx);
}

#if SDL_VERSION_ATLEAST(3, 4, 0)
ELI_TEST(keyboard_shown_hidden_reach_io) {
    eli_context *ctx = setup();
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_SCREEN_KEYBOARD_SHOWN;
    ELI_ASSERT_TRUE(eli_sdl3_platform_process_event(&e));
    ELI_ASSERT_TRUE(ctx->io.screen_keyboard_visible);
    e.type = SDL_EVENT_SCREEN_KEYBOARD_HIDDEN;
    ELI_ASSERT_TRUE(eli_sdl3_platform_process_event(&e));
    ELI_ASSERT_FALSE(ctx->io.screen_keyboard_visible);
    teardown(ctx);
}

ELI_TEST(trackpad_pinch_reaches_io) {
    eli_context *ctx = setup();
    SDL_Event e = mouse_motion(0, 60, 70);
    eli_sdl3_platform_process_event(&e);
    test_ui_frame(NULL);
    SDL_zero(e);
    e.type = SDL_EVENT_PINCH_UPDATE;
    e.pinch.windowID = SDL_GetWindowID(g_window);
    e.pinch.scale = 1.5f;
    ELI_ASSERT_TRUE(eli_sdl3_platform_process_event(&e));
    eli_get_io()->delta_time = 1.0f / 60.0f;
    eli_frame_begin();
    ELI_ASSERT_FLT_NEAR(ctx->io.pinch_scale, 1.5f, 0.0001f);
    ELI_ASSERT_FLT_NEAR(ctx->io.pinch_center.x, 60.0f, 0.0001f);
    eli_frame_end();
    teardown(ctx);
}
#endif

int main(void)
{
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");       /* nothing is shown */
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        printf("test_sdl3_input: SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    g_window = SDL_CreateWindow("test_sdl3_input", 320, 240, SDL_WINDOW_HIDDEN);
    if (!g_window) {
        printf("test_sdl3_input: SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    int rc = eli_test_run_all();
    SDL_DestroyWindow(g_window);
    SDL_Quit();
    return rc;
}
