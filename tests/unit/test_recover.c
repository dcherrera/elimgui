/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file test_recover.c
 * @brief Unit tests for eli_recover_save / eli_recover_to: a call that stops part
 *        way (child, popup, styles, colors, ids, fonts, flags, widths, wrap,
 *        groups, disabled, clip rects left open) is unwound to the saved depths,
 *        styles get their old values back, and the frame then ends and the next
 *        one runs as usual.
 *
 * @status In use.
 * @issues None
 * @todo None
 */
#include "eli_test.h"

#include <eli/elimgui.h>

#define TEST_DT (1.0f / 60.0f)

static eli_font_atlas *g_atlas = NULL;

static eli_context *setup(void)
{
    eli_context *ctx = eli_create_context();
    ctx->io.delta_time = TEST_DT;
    ctx->io.display_size = eli_make_vec2(1024.0f, 768.0f);
    g_atlas = eli_font_atlas_create();
    eli_font *f = eli_font_atlas_add_font_default(g_atlas, NULL);
    eli_font_atlas_build(g_atlas);
    eli_push_font(f);
    return ctx;
}

static void teardown(eli_context *ctx)
{
    eli_destroy_context(ctx);
    eli_font_atlas_destroy(g_atlas);
    g_atlas = NULL;
}

static void frame_begin(void)
{
    eli_new_frame();
    eli_input_update_begin_frame();
    eli_window_new_frame();
    eli_popup_new_frame();
}

static void frame_end(void)
{
    eli_popup_end_frame();
    eli_window_render();
    eli_render();
    eli_input_update_end_frame();
}

static void host_begin(void)
{
    eli_set_next_window_pos(eli_make_vec2(0.0f, 0.0f), 0, eli_make_vec2(0.0f, 0.0f));
    eli_set_next_window_size(eli_make_vec2(600.0f, 400.0f), 0);
    eli_begin("Host", NULL, 0);
}

/* What a faulting call leaves open: everything pushed, nothing popped. */
static void unbalanced_call(void)
{
    eli_push_id("plugin");
    eli_push_style_color(ELI_COL_TEXT, 0xFF00FF00u);
    eli_push_style_var(ELI_STYLE_VAR_ALPHA, 0.25f);
    eli_push_item_width(80.0f);
    eli_push_text_wrap_pos(120.0f);
    eli_begin_group();
    eli_push_clip_rect(eli_make_vec2(10.0f, 10.0f), eli_make_vec2(50.0f, 50.0f), true);
    eli_begin_disabled(true);
    eli_push_font(eli_get_font());
    eli_begin_child("pane", eli_make_vec2(200.0f, 100.0f), 0, 0);
    eli_push_id("inner");
    eli_open_popup("menu", 0);
    eli_begin_popup("menu", 0);
    eli_push_style_color(ELI_COL_TEXT, 0xFF0000FFu);
}

ELI_TEST(recover_returns_every_stack_to_its_saved_depth) {
    eli_context *ctx = setup();
    frame_begin();
    host_begin();
    eli_recover_point at;
    eli_recover_save(&at);
    eli_col32 text0 = eli_get_color_u32(ELI_COL_TEXT, 1.0f);
    float alpha0 = ctx->style.alpha;
    int flags0 = ctx->current_item_flags;
    eli_window *host = ctx->current_window;

    unbalanced_call();
    ELI_ASSERT_GT(ctx->window_stack_size, at.window_stack_size);
    ELI_ASSERT_GT(g_eli_begin_popup_count, at.begin_popup_count);

    eli_recover_to(&at);
    ELI_ASSERT_EQ(ctx->window_stack_size, at.window_stack_size);
    ELI_ASSERT_TRUE(ctx->current_window == host);
    ELI_ASSERT_EQ(g_eli_begin_popup_count, at.begin_popup_count);
    ELI_ASSERT_EQ(g_eli_open_popup_count, at.open_popup_count);
    ELI_ASSERT_EQ(ctx->id_stack_size, at.id_stack_size);
    ELI_ASSERT_EQ(ctx->font_stack_size, at.font_stack_size);
    ELI_ASSERT_EQ(ctx->color_stack_size, at.color_stack_size);
    ELI_ASSERT_EQ(ctx->style_var_stack_size, at.style_var_stack_size);
    ELI_ASSERT_EQ(ctx->item_flags_stack_size, at.item_flags_stack_size);
    ELI_ASSERT_EQ(ctx->item_width_stack_size, at.item_width_stack_size);
    ELI_ASSERT_EQ(ctx->text_wrap_pos_stack_size, at.text_wrap_pos_stack_size);
    ELI_ASSERT_EQ(ctx->group_stack_size, at.group_stack_size);
    ELI_ASSERT_EQ(eli_disabled__stack_size, at.disabled_stack_size);
    ELI_ASSERT_EQ(host->draw_list.clip_rect_stack_count, at.clip_depth);
    ELI_ASSERT_EQ(eli_get_color_u32(ELI_COL_TEXT, 1.0f), text0);
    ELI_ASSERT_FLT_NEAR(ctx->style.alpha, alpha0, 0.0001f);
    ELI_ASSERT_EQ(ctx->current_item_flags, flags0);

    eli_end();   /* the host's own end, as after any call */
    ELI_ASSERT_EQ(ctx->window_stack_size, 0);
    ELI_ASSERT_EQ(ctx->id_stack_size, 0);
    frame_end();

    frame_begin();   /* the next frame runs as usual */
    host_begin();
    eli_text("after");
    eli_end();
    frame_end();
    ELI_ASSERT_EQ(ctx->window_stack_size, 0);
    teardown(ctx);
}

ELI_TEST(recover_leaves_a_balanced_call_alone) {
    eli_context *ctx = setup();
    frame_begin();
    host_begin();
    eli_recover_point at;
    eli_recover_save(&at);
    eli_push_id("ok");
    eli_text("drawn");
    eli_pop_id();
    int ids = ctx->id_stack_size, windows = ctx->window_stack_size;
    eli_recover_to(&at);
    ELI_ASSERT_EQ(ctx->id_stack_size, ids);
    ELI_ASSERT_EQ(ctx->window_stack_size, windows);
    eli_end();
    frame_end();
    teardown(ctx);
}

ELI_TEST(recover_is_a_noop_on_another_context) {
    eli_context *ctx = setup();
    frame_begin();
    host_begin();
    eli_recover_point at;
    eli_recover_save(&at);
    at.ctx = NULL;   /* not this context */
    eli_push_id("kept");
    int ids = ctx->id_stack_size;
    eli_recover_to(&at);
    ELI_ASSERT_EQ(ctx->id_stack_size, ids);
    eli_pop_id();
    eli_end();
    frame_end();
    teardown(ctx);
}

ELI_TEST_MAIN()
