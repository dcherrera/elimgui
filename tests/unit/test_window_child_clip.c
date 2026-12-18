/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file test_window_child_clip.c
 * @brief A child window is clipped by its parent (Dear ImGui's host clip rect): a child placed
 *        partly outside its parent's work area draws nothing past it (background, contents,
 *        a grandchild), its clip_rect is the intersection so items past the parent are culled,
 *        and the part outside the parent is not hoverable.
 *
 * @status Child clipping coverage (Argus Cards Kanban, 2026-12-18).
 * @issues None
 * @todo None
 */
#include "eli_test.h"

#include <eli/layout/eli_layout.h>
#include <eli/window/eli_window.h>

#define TEST_DT (1.0f / 60.0f)

static eli_context *setup(void)
{
    eli_context *ctx = eli_create_context();
    ctx->io.delta_time = TEST_DT;
    ctx->io.display_size = eli_make_vec2(1024.0f, 768.0f);
    ctx->font_size = 13.0f;
    return ctx;
}

static void frame_begin(void)
{
    eli_new_frame();
    eli_input_update_begin_frame();
    eli_window_new_frame();
}

static void frame_end(void)
{
    eli_window_render();
    eli_render();
    eli_input_update_end_frame();
}

/** True when every drawing command of `dl` is scissored inside `r`. */
static bool cmds_inside(const eli_draw_list *dl, eli_rect r)
{
    for (uint32_t i = 0; i < dl->cmd_count; i++) {
        const eli_draw_cmd *c = &dl->cmds[i];
        if (c->elem_count == 0)
            continue;
        if (c->clip_rect.x < r.x - 0.01f || c->clip_rect.y < r.y - 0.01f ||
            c->clip_rect.x + c->clip_rect.w > r.x + r.w + 0.01f ||
            c->clip_rect.y + c->clip_rect.h > r.y + r.h + 0.01f)
            return false;
    }
    return true;
}

/* Parent at (100,100) 300x200; a 200x100 child at (350,150) runs 150 pt past its right edge,
 * with a 100x50 grandchild at (380,170) wholly past it. */
static void layout(eli_window **parent, eli_window **child, eli_window **grand)
{
    eli_set_next_window_pos(eli_make_vec2(100.0f, 100.0f), 0, eli_make_vec2(0.0f, 0.0f));
    eli_set_next_window_size(eli_make_vec2(300.0f, 200.0f), 0);
    eli_begin("Host", NULL, ELI_WINDOW_NO_TITLEBAR);
    *parent = eli_get_current_window();
    eli_set_cursor_screen_pos(eli_make_vec2(350.0f, 150.0f));
    eli_begin_child("kid", eli_make_vec2(200.0f, 100.0f), ELI_CHILD_BORDERS, 0);
    *child = eli_get_current_window();
    eli_draw_list_add_rect_filled(&(*child)->draw_list, eli_make_vec2(350.0f, 150.0f),
                                  eli_make_vec2(550.0f, 250.0f), 0xff00ff00u, 0.0f, 0);
    eli_set_cursor_screen_pos(eli_make_vec2(380.0f, 170.0f));
    eli_begin_child("grand", eli_make_vec2(100.0f, 50.0f), 0, 0);
    *grand = eli_get_current_window();
    eli_draw_list_add_rect_filled(&(*grand)->draw_list, eli_make_vec2(380.0f, 170.0f),
                                  eli_make_vec2(480.0f, 220.0f), 0xff0000ffu, 0.0f, 0);
    eli_end_child();
    eli_end_child();
    eli_end();
}

ELI_TEST(child_draws_inside_parent) {
    eli_context *ctx = setup();
    eli_window *parent = NULL, *child = NULL, *grand = NULL;
    frame_begin();
    layout(&parent, &child, &grand);
    frame_end();
    eli_rect host = parent->content_region_rect;
    ELI_ASSERT_TRUE(cmds_inside(&child->draw_list, host));
    ELI_ASSERT_TRUE(cmds_inside(&grand->draw_list, host));
    eli_destroy_context(ctx);
}

ELI_TEST(child_clip_rect_is_the_intersection) {
    eli_context *ctx = setup();
    eli_window *parent = NULL, *child = NULL, *grand = NULL;
    frame_begin();
    layout(&parent, &child, &grand);
    frame_end();
    float host_r = parent->content_region_rect.x + parent->content_region_rect.w;
    ELI_ASSERT_TRUE(child->clip_rect.x + child->clip_rect.w <= host_r + 0.01f);
    ELI_ASSERT_TRUE(grand->clip_rect.x + grand->clip_rect.w <= host_r + 0.01f);
    eli_destroy_context(ctx);
}

ELI_TEST(child_past_parent_not_hovered) {
    eli_context *ctx = setup();
    eli_window *parent = NULL, *child = NULL, *grand = NULL;
    for (int i = 0; i < 2; i++) {
        frame_begin();
        layout(&parent, &child, &grand);
        frame_end();
    }
    ctx->io.mouse_pos = eli_make_vec2(450.0f, 200.0f);   /* in the child, past the parent */
    eli_window *hit = eli_window_find_hovered(ctx);
    ELI_ASSERT_TRUE(hit != child && hit != grand);
    ctx->io.mouse_pos = eli_make_vec2(370.0f, 200.0f);   /* in the child, inside the parent */
    ELI_ASSERT_EQ(eli_window_find_hovered(ctx), child);
    eli_destroy_context(ctx);
}

ELI_TEST_MAIN()
