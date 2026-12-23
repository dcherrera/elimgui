/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_recover.h
 * @brief Recover the per-frame stacks after a call that never returned normally:
 *        eli_recover_save records the depths, eli_recover_to ends the windows,
 *        children and popups begun since, and pops styles, colors, ids, fonts,
 *        item flags, widths, wrap positions, groups, disabled scopes and clip
 *        rects back to them.
 *
 * @status In use (a host that jumps out of a faulting plugin call).
 * @issues Depths, not contents: a call that popped below its start is not undone;
 *         groups begun since are dropped without restoring the layout cursor.
 * @todo None
 */
#ifndef ELI_UTIL_ELI_RECOVER_H
#define ELI_UTIL_ELI_RECOVER_H

#include "../core/eli_platform.h"

#include "../core/eli_context.h"
#include "../font/eli_font.h"
#include "../id/eli_id.h"
#include "../interaction/eli_clip.h"
#include "../interaction/eli_disabled.h"
#include "../layout/eli_layout.h"
#include "../style/eli_style.h"
#include "../widgets/eli_popup.h"
#include "../window/eli_window.h"

/** The depths eli_recover_to returns to. Plain data: keep it on the stack. */
typedef struct eli_recover_point {
    const eli_context *ctx;   /* the context saved (NULL: none was current) */
    int window_stack_size;
    int begin_popup_count;
    int open_popup_count;
    int id_stack_size;
    int font_stack_size;
    int color_stack_size;
    int style_var_stack_size;
    int item_flags_stack_size;
    int item_width_stack_size;
    int text_wrap_pos_stack_size;
    int group_stack_size;
    int disabled_stack_size;
    int clip_depth;           /* the current window's draw-list clip stack (-1: no window) */
} eli_recover_point;

/**
 * Record the current depths into `p`.
 *
 * Thread-safe: no  Reentrant: yes
 */
static inline void eli_recover_save(eli_recover_point *p)
{
    eli_context *ctx = eli_get_current_context();
    *p = (eli_recover_point){ 0 };
    p->ctx = ctx;
    p->clip_depth = -1;
    if (ctx == NULL)
        return;
    p->window_stack_size = ctx->window_stack_size;
    p->begin_popup_count = g_eli_begin_popup_count;
    p->open_popup_count = g_eli_open_popup_count;
    p->id_stack_size = ctx->id_stack_size;
    p->font_stack_size = ctx->font_stack_size;
    p->color_stack_size = ctx->color_stack_size;
    p->style_var_stack_size = ctx->style_var_stack_size;
    p->item_flags_stack_size = ctx->item_flags_stack_size;
    p->item_width_stack_size = ctx->item_width_stack_size;
    p->text_wrap_pos_stack_size = ctx->text_wrap_pos_stack_size;
    p->group_stack_size = ctx->group_stack_size;
    p->disabled_stack_size = eli_disabled__stack_size;
    if (ctx->current_window != NULL)
        p->clip_depth = ctx->current_window->draw_list.clip_rect_stack_count;
}

/**
 * Return every stack to the depths in `p` (saved by eli_recover_save in the same
 * frame, on the same context). Windows and popups are ended innermost first, then
 * the style, id, font and layout stacks are popped, so popped styles get their
 * saved values back. A stack already at or below its saved depth is left alone.
 * A no-op when the current context is not the one saved.
 *
 * Thread-safe: no  Reentrant: no
 */
static inline void eli_recover_to(const eli_recover_point *p)
{
    eli_context *ctx = eli_get_current_context();
    if (ctx == NULL || ctx != p->ctx)
        return;
    while (ctx->window_stack_size > p->window_stack_size) {
        eli_window *top = ctx->current_window;
        if (g_eli_begin_popup_count > p->begin_popup_count &&
            g_eli_begin_popup_stack[g_eli_begin_popup_count - 1].window == top)
            eli_end_popup();   /* pops the begin-popup entry and the window */
        else
            eli_end();
    }
    if (g_eli_begin_popup_count > p->begin_popup_count)
        g_eli_begin_popup_count = p->begin_popup_count;
    eli_close_popup_to_level(p->open_popup_count);   /* popups opened since stay shut */
    if (ctx->current_window != NULL && p->clip_depth >= 0)
        while (ctx->current_window->draw_list.clip_rect_stack_count > p->clip_depth)
            eli_pop_clip_rect();
    if (eli_disabled__stack_size > p->disabled_stack_size)
        eli_disabled__stack_size = p->disabled_stack_size;   /* its flags and alpha pop below */
    if (ctx->style_var_stack_size > p->style_var_stack_size)
        eli_pop_style_var(ctx->style_var_stack_size - p->style_var_stack_size);
    if (ctx->color_stack_size > p->color_stack_size)
        eli_pop_style_color(ctx->color_stack_size - p->color_stack_size);
    while (ctx->item_flags_stack_size > p->item_flags_stack_size)
        eli_pop_item_flag();
    while (ctx->item_width_stack_size > p->item_width_stack_size)
        eli_pop_item_width();
    while (ctx->text_wrap_pos_stack_size > p->text_wrap_pos_stack_size)
        eli_pop_text_wrap_pos();
    if (ctx->group_stack_size > p->group_stack_size)
        ctx->group_stack_size = p->group_stack_size;
    while (ctx->font_stack_size > p->font_stack_size)
        eli_pop_font();
    while (ctx->id_stack_size > p->id_stack_size)
        eli_pop_id();
}

#endif /* ELI_UTIL_ELI_RECOVER_H */
