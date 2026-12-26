/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file test_text_input_flags.c
 * @brief Keyboard stage 1 (spec §11, D10/D11; NativePlatformPlan F4): the active
 *        field's caret rect and keyboard flags in io, the platform text-input
 *        driver called on change only, config_screen_keyboard, custom widgets
 *        through eli_set_text_input_rect, and the keyboard-visible report.
 *
 * @status In use.
 * @issues None
 * @todo None
 */
#include "eli_test.h"
#include "eli_test_ui.h"

static char g_buf[64] = "abc";
static eli_input_text_flags g_flags;
static bool g_multiline;
static bool g_custom;              /* a custom widget reports a caret instead */
static eli_rect g_frame;           /* the field's frame */

static int g_calls;
static eli_text_input_data g_last;

static void driver(void *user_data, const eli_text_input_data *d)
{
    (void)user_data;
    g_calls++;
    g_last = *d;
}

static void ui_field(void)
{
    eli_set_next_window_pos(eli_make_vec2(0, 0), ELI_COND_ALWAYS, eli_make_vec2(0, 0));
    eli_set_next_window_size(eli_make_vec2(300, 200), ELI_COND_ALWAYS);
    if (eli_begin("Win", NULL, 0)) {
        if (g_multiline)
            eli_input_text_multiline("Field", g_buf, sizeof(g_buf), eli_make_vec2(0, 0), g_flags,
                                     NULL, NULL);
        else
            eli_input_text("Field", g_buf, sizeof(g_buf), g_flags, NULL, NULL);
        eli_vec2 mn = eli_get_item_rect_min(), mx = eli_get_item_rect_max();
        g_frame = eli_make_rect(mn.x, mn.y, mx.x - mn.x, mx.y - mn.y);
        if (g_custom) {
            eli_set_text_input_rect(eli_make_rect(42, 43, 1, 13));
            eli_set_text_input_flags(ELI_TEXT_INPUT_NO_AUTOCORRECT | ELI_TEXT_INPUT_NO_AUTOCAPS);
        }
    }
    eli_end();
}

static eli_context *setup(eli_input_text_flags flags, bool multiline)
{
    snprintf(g_buf, sizeof(g_buf), "abc");
    g_flags = flags;
    g_multiline = multiline;
    g_custom = false;
    g_calls = 0;
    memset(&g_last, 0, sizeof(g_last));
    eli_context *ctx = test_ui_setup();
    ctx->io.platform_set_text_input_fn = driver;
    test_ui_frames(ui_field, 2);
    return ctx;
}

static void activate(void)
{
    test_ui_click(ui_field, eli_make_vec2(g_frame.x + 4.0f, g_frame.y + g_frame.h * 0.5f));
}

ELI_TEST(active_field_reports_caret_and_text_type) {
    eli_context *ctx = setup(0, false);
    ELI_ASSERT_FALSE(ctx->io.want_text_input);
    activate();
    ELI_ASSERT_TRUE(ctx->io.want_text_input);
    eli_rect r = ctx->io.text_input_rect;
    ELI_ASSERT_TRUE(r.h > 0.0f);
    ELI_ASSERT_TRUE(r.x >= g_frame.x && r.x <= g_frame.x + g_frame.w);
    ELI_ASSERT_TRUE(r.y >= g_frame.y && r.y + r.h <= g_frame.y + g_frame.h);
    ELI_ASSERT_EQ(ctx->io.text_input_flags, ELI_TEXT_INPUT_TYPE_TEXT);
    test_ui_teardown(ctx);
}

ELI_TEST(caret_rect_follows_typing) {
    eli_context *ctx = setup(0, false);
    activate();
    eli_io_add_key_event(ELI_KEY_END, true);
    test_ui_frame(ui_field);
    eli_io_add_key_event(ELI_KEY_END, false);
    test_ui_frame(ui_field);
    float x0 = ctx->io.text_input_rect.x;
    eli_io_add_input_character('d');
    test_ui_frame(ui_field);
    ELI_ASSERT_TRUE(ctx->io.text_input_rect.x > x0);
    test_ui_teardown(ctx);
}

ELI_TEST(flags_pick_the_keyboard) {
    eli_context *ctx = setup(ELI_INPUT_TEXT_CHARS_DECIMAL, false);
    activate();
    ELI_ASSERT_EQ(ctx->io.text_input_flags, ELI_TEXT_INPUT_TYPE_NUMBER);
    test_ui_teardown(ctx);

    ctx = setup(ELI_INPUT_TEXT_PASSWORD, false);
    activate();
    ELI_ASSERT_EQ(ctx->io.text_input_flags & ELI_TEXT_INPUT_TYPE_MASK, ELI_TEXT_INPUT_TYPE_PASSWORD);
    test_ui_teardown(ctx);

    ctx = setup(ELI_INPUT_TEXT_NO_AUTOCORRECT, false);
    activate();
    ELI_ASSERT_EQ(ctx->io.text_input_flags,
                  ELI_TEXT_INPUT_TYPE_TEXT | ELI_TEXT_INPUT_NO_AUTOCORRECT | ELI_TEXT_INPUT_NO_AUTOCAPS);
    test_ui_teardown(ctx);

    ctx = setup(0, true);
    activate();
    ELI_ASSERT_EQ(ctx->io.text_input_flags, ELI_TEXT_INPUT_TYPE_TEXT | ELI_TEXT_INPUT_MULTILINE);
    test_ui_teardown(ctx);
}

ELI_TEST(read_only_field_wants_no_text) {
    eli_context *ctx = setup(ELI_INPUT_TEXT_READ_ONLY, false);
    activate();
    ELI_ASSERT_FALSE(ctx->io.want_text_input);
    ELI_ASSERT_EQ(ctx->io.text_input_flags, 0);
    test_ui_teardown(ctx);
}

ELI_TEST(driver_hears_changes_only) {
    eli_context *ctx = setup(ELI_INPUT_TEXT_NO_AUTOCORRECT, false);
    ELI_ASSERT_EQ(g_calls, 1);                     /* first frame: "no text input" */
    ELI_ASSERT_FALSE(g_last.want);
    activate();
    ELI_ASSERT_EQ(g_calls, 2);                     /* rises with its keyboard */
    ELI_ASSERT_TRUE(g_last.want);
    ELI_ASSERT_TRUE(g_last.show_screen_keyboard);
    ELI_ASSERT_TRUE((g_last.flags & ELI_TEXT_INPUT_NO_AUTOCORRECT) != 0);
    ELI_ASSERT_FLT_NEAR(g_last.rect.y, ctx->io.text_input_rect.y, 0.0001f);
    test_ui_frames(ui_field, 3);
    ELI_ASSERT_EQ(g_calls, 2);                     /* nothing changed: not called */
    eli_io_add_input_character('x');
    test_ui_frame(ui_field);
    ELI_ASSERT_EQ(g_calls, 3);                     /* the caret moved */
    eli_io_add_key_event(ELI_KEY_ENTER, true);     /* commit: the field lets go */
    test_ui_frame(ui_field);
    eli_io_add_key_event(ELI_KEY_ENTER, false);
    test_ui_frame(ui_field);
    ELI_ASSERT_FALSE(g_last.want);
    ELI_ASSERT_FALSE(g_last.show_screen_keyboard);
    test_ui_teardown(ctx);
}

ELI_TEST(screen_keyboard_never_keeps_it_hidden) {
    eli_context *ctx = setup(0, false);
    ctx->io.config_screen_keyboard = ELI_SCREEN_KEYBOARD_NEVER;
    activate();
    ELI_ASSERT_TRUE(g_last.want);                  /* hardware-keyboard text still flows */
    ELI_ASSERT_FALSE(g_last.show_screen_keyboard);
    test_ui_teardown(ctx);
}

ELI_TEST(custom_widget_reports_its_caret) {
    eli_context *ctx = setup(0, false);
    g_custom = true;
    test_ui_frame(ui_field);
    ELI_ASSERT_TRUE(ctx->io.want_text_input);
    ELI_ASSERT_FLT_NEAR(ctx->io.text_input_rect.x, 42.0f, 0.0001f);
    ELI_ASSERT_FLT_NEAR(ctx->io.text_input_rect.y, 43.0f, 0.0001f);
    ELI_ASSERT_EQ(ctx->io.text_input_flags, ELI_TEXT_INPUT_NO_AUTOCORRECT | ELI_TEXT_INPUT_NO_AUTOCAPS);
    ELI_ASSERT_TRUE(g_last.want);
    g_custom = false;
    test_ui_frame(ui_field);
    ELI_ASSERT_FALSE(ctx->io.want_text_input);
    ELI_ASSERT_FLT_NEAR(ctx->io.text_input_rect.h, 0.0f, 0.0001f);
    ELI_ASSERT_FALSE(g_last.want);
    test_ui_teardown(ctx);
}

ELI_TEST(keyboard_visible_report_builds_a_frame) {
    eli_context *ctx = setup(0, false);
    test_ui_frames(ui_field, 3);
    ELI_ASSERT_TRUE(eli_get_redraw_timeout() < 0.0f);   /* idle */
    eli_io_set_screen_keyboard_visible(true);      /* a backend event, between frames */
    ELI_ASSERT_TRUE(ctx->io.screen_keyboard_visible);
    ELI_ASSERT_FLT_NEAR(eli_get_redraw_timeout(), 0.0f, 0.0001f);
    test_ui_teardown(ctx);
}

ELI_TEST(no_driver_is_fine) {
    eli_context *ctx = setup(0, false);
    ctx->io.platform_set_text_input_fn = NULL;
    activate();
    ELI_ASSERT_TRUE(ctx->io.want_text_input);
    test_ui_teardown(ctx);
}

ELI_TEST_MAIN()
