/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_diagram_widget.h
 * @brief The diagram widget: eli_diagram / eli_diagram_ex parse (cached) and
 *        lay out a mermaid-style text, size the item, and draw it through the
 *        window draw list; on errors they draw an inline error box instead
 *        (never a crash). eli_diagram_errors and eli_diagram_hovered_node read
 *        the cached state back.
 *
 * @status Diagram core.
 * @issues None
 * @todo None
 */
#ifndef ELI_DIAGRAM_ELI_DIAGRAM_WIDGET_H
#define ELI_DIAGRAM_ELI_DIAGRAM_WIDGET_H

#include "eli_diagram_cache.h"
#include "eli_diagram_flowchart_draw.h"
#include "eli_diagram_gantt_draw.h"

#include "../widgets/eli_widget_behavior.h"
#include "../window/eli_window_query.h"

/** Space around a diagram inside its item, in pixels. */
#define ELI_DIAGRAM_MARGIN 4.0f

/** Size of the inline error box for an entry's first errors. */
static inline eli_vec2 eli_diagram__error_box_size(const eli_diagram__entry *e)
{
    char line[160];
    float w = eli_calc_text_size("diagram error", NULL).x;
    int n = e->errors.count < ELI_DIAGRAM_ERROR_LINES ? e->errors.count : ELI_DIAGRAM_ERROR_LINES;
    for (int i = 0; i < n; i++) {
        const eli_diagram_error *er = &ELI_DIAGRAM__AT(e->errors, eli_diagram_error, i);
        snprintf(line, sizeof(line), "line %d, col %d: %s", er->line, er->col, er->message);
        w = eli_max_f(w, eli_calc_text_size(line, NULL).x);
    }
    float rows = (float)(n + 1 + (e->errors.count > n ? 1 : 0));
    return eli_make_vec2(w + 4.0f * ELI_DIAGRAM_MARGIN,
                         rows * eli_get_text_line_height() + 2.0f * ELI_DIAGRAM_MARGIN);
}

/** Draw the inline error box: a title, the first errors, and how many more. */
static inline void eli_diagram__draw_error_box(eli_draw_list *dl, const eli_diagram__entry *e,
                                               eli_rect bb)
{
    eli_vec2 a = eli_make_vec2(bb.x, bb.y), b = eli_make_vec2(bb.x + bb.w, bb.y + bb.h);
    eli_draw_list_add_rect_filled(dl, a, b, eli_get_color_u32(ELI_COL_FRAME_BG, 1.0f), 3.0f,
                                  ELI_DRAW_ROUND_CORNERS_ALL);
    eli_draw_list_add_rect(dl, a, b, eli_get_color_u32(ELI_COL_BORDER, 1.0f), 3.0f,
                           ELI_DRAW_ROUND_CORNERS_ALL, 1.0f);
    eli_col32 text = eli_get_color_u32(ELI_COL_TEXT, 1.0f);
    float lh = eli_get_text_line_height(), x = bb.x + 2.0f * ELI_DIAGRAM_MARGIN;
    float y = bb.y + ELI_DIAGRAM_MARGIN;
    eli_draw_list_add_text(dl, eli_make_vec2(x, y), text, "diagram error", NULL);
    char line[160];
    int n = e->errors.count < ELI_DIAGRAM_ERROR_LINES ? e->errors.count : ELI_DIAGRAM_ERROR_LINES;
    for (int i = 0; i < n; i++) {
        const eli_diagram_error *er = &ELI_DIAGRAM__AT(e->errors, eli_diagram_error, i);
        snprintf(line, sizeof(line), "line %d, col %d: %s", er->line, er->col, er->message);
        y += lh;
        eli_draw_list_add_text(dl, eli_make_vec2(x, y), text, line, NULL);
    }
    if (e->errors.count > n) {
        snprintf(line, sizeof(line), "(%d more)", e->errors.count - n);
        eli_draw_list_add_text(dl, eli_make_vec2(x, y + lh),
                               eli_get_color_u32(ELI_COL_TEXT_DISABLED, 1.0f), line, NULL);
    }
}

/**
 * Lay the entry out again when it has no layout or the font changed. A failed
 * layout becomes an error on the entry.
 */
static inline void eli_diagram__ensure_layout(eli_diagram__entry *e)
{
    const eli_font *font = eli_get_font();
    float size = eli_get_font_size();
    if (e->errors.count > 0 || (e->laid_out && e->layout_font == font && e->layout_size == size))
        return;
    e->laid_out = false;
    if (e->kind != ELI_DIAGRAM__KIND_FLOWCHART) {
        e->laid_out = true;     /* the other kinds lay themselves out while drawing */
        return;
    }
    if (e->kind != ELI_DIAGRAM__KIND_FLOWCHART)
        return;
    if (!eli_diagram__flow_layout_run(e->text, &e->flow, &e->layout, size)) {
        eli_diagram__entry_error(e, 1, 1, e->layout.too_large
                                              ? "too many nodes and bends to lay out (limit 8192)"
                                              : "out of memory");
        return;
    }
    e->laid_out = true;
    e->layout_font = font;
    e->layout_size = size;
}

/** The scale a diagram of natural size `nat` draws at in an item of size `sz`. */
static inline float eli_diagram__scale(eli_vec2 nat, eli_vec2 sz, eli_diagram_flags flags)
{
    float sx = nat.x > 0.0f ? sz.x / nat.x : 1.0f, sy = nat.y > 0.0f ? sz.y / nat.y : 1.0f;
    if (flags & ELI_DIAGRAM_FIT)
        return fminf(sx, sy);
    return fminf(1.0f, sx);
}

/** Natural size of a flowchart or timeline (layout pixels plus margins). */
static inline eli_vec2 eli_diagram__natural(const eli_diagram__entry *e)
{
    eli_vec2 n = eli_make_vec2(e->layout.width, e->layout.height);
    if (e->kind == ELI_DIAGRAM__KIND_TIMELINE) {
        eli_diagram__tl_metrics m = eli_diagram__tl_measure(e->text, &e->timeline);
        n = eli_diagram__tl_size(&e->timeline, &m);
    }
    return eli_make_vec2(n.x + 2.0f * ELI_DIAGRAM_MARGIN, n.y + 2.0f * ELI_DIAGRAM_MARGIN);
}

/** Draw a gantt chart filling the width (its own sizing; hover shows a tooltip). */
static inline bool eli_diagram__gantt_widget(eli_diagram__entry *e, eli_vec2 size, float avail)
{
    eli_window *win = eli_get_current_context()->current_window;
    float w = size.x > 0.0f ? size.x : avail;
    eli_diagram__gantt_geom m = eli_diagram__gantt_layout(e->text, &e->gantt, win->cursor_pos, w);
    eli_vec2 sz = eli_make_vec2(w, size.y > 0.0f ? size.y : m.height);
    eli_rect bb = eli_make_rect(win->cursor_pos.x, win->cursor_pos.y, sz.x, sz.y);
    eli_item_size(sz, 0.0f);
    if (!eli_item_add(e->id, bb, 0))
        return true;
    eli_draw_list *dl = eli_get_window_draw_list();
    eli_vec2 bmin = eli_make_vec2(bb.x, bb.y), bmax = eli_make_vec2(bb.x + bb.w, bb.y + bb.h);
    eli_draw_list_push_clip_rect(dl, bmin, bmax, true);
    eli_diagram__gantt_draw(dl, e->text, &e->gantt, &m);
    eli_draw_list_pop_clip_rect(dl);
    e->hovered = -1;
    if (eli_is_window_hovered() && eli_is_mouse_hovering_rect(bmin, bmax, true))
        e->hovered = eli_diagram__gantt_task_at(&e->gantt, &m, eli_get_mouse_pos());
    if (e->hovered >= 0)
        eli_diagram__gantt_tooltip(e->text, &e->gantt, e->hovered);
    return true;
}

/**
 * Draw a mermaid-style diagram from text (see docs/diagrams.md for the subset).
 * The text is parsed and laid out only when it changes. Bad text draws an error
 * box listing the first errors (unless ELI_DIAGRAM_NO_ERRORS_INLINE).
 *
 * @param label     Id of the widget (its cache entry).
 * @param text      Diagram text (need not be NUL-terminated).
 * @param text_len  Bytes of text.
 * @param size      Item size; 0 components take the diagram's size (scaled down
 *                  to the content width; gantt and xy charts fill the width).
 *                  ELI_DIAGRAM_FIT scales flowcharts and timelines to `size`.
 * @param flags     eli_diagram_flags.
 * @return          true when the diagram drew, false on errors (or when skipped).
 *
 * Thread-safe: no  Reentrant: no
 */
static inline bool eli_diagram_ex(const char *label, const char *text, int text_len, eli_vec2 size,
                                  eli_diagram_flags flags)
{
    eli_context *ctx = eli_get_current_context();
    if (ctx == NULL || ctx->current_window == NULL || ctx->current_window->skip_items)
        return false;
    eli_diagram__cache_compact(ctx);
    eli_diagram__entry *e = eli_diagram__cache_get(eli_get_id(label));
    if (e == NULL)
        return false;
    e->last_frame = ctx->frame_count;
    bool has_text = text != NULL && text_len > 0;
    eli_diagram__entry_set_text(e, has_text ? text : "", has_text ? text_len : 0);
    eli_diagram__ensure_layout(e);
    bool ok = e->errors.count == 0 && e->laid_out;
    if (!ok && (flags & ELI_DIAGRAM_NO_ERRORS_INLINE))
        return false;
    float avail = eli_max_f(eli_get_content_region_avail().x, 1.0f);
    if (ok && e->kind == ELI_DIAGRAM__KIND_XYCHART)
        return eli_diagram__xy_draw(label, &e->xy, size);
    if (ok && e->kind == ELI_DIAGRAM__KIND_GANTT)
        return eli_diagram__gantt_widget(e, size, avail);

    eli_window *win = ctx->current_window;
    eli_vec2 nat = ok ? eli_diagram__natural(e) : eli_diagram__error_box_size(e);
    eli_vec2 sz = eli_make_vec2(size.x > 0.0f ? size.x : fminf(nat.x, avail),
                                size.y > 0.0f ? size.y : 0.0f);
    eli_vec2 room = eli_make_vec2(sz.x, size.y > 0.0f ? sz.y : FLT_MAX);
    float scale = ok ? eli_diagram__scale(nat, room, flags) : 1.0f;
    if (sz.y <= 0.0f)
        sz.y = nat.y * scale;
    eli_rect bb = eli_make_rect(win->cursor_pos.x, win->cursor_pos.y, sz.x, sz.y);
    eli_item_size(sz, 0.0f);
    if (!eli_item_add(e->id, bb, 0))
        return ok;
    eli_draw_list *dl = eli_get_window_draw_list();
    if (!ok) {
        eli_diagram__draw_error_box(dl, e, bb);
        return false;
    }
    eli_diagram__view view = { eli_make_vec2(bb.x + ELI_DIAGRAM_MARGIN * scale,
                                             bb.y + ELI_DIAGRAM_MARGIN * scale),
                               scale, eli_get_font(), eli_get_font_size() * scale };
    eli_vec2 bmin = eli_make_vec2(bb.x, bb.y), bmax = eli_make_vec2(bb.x + bb.w, bb.y + bb.h);
    eli_draw_list_push_clip_rect(dl, bmin, bmax, true);
    if (e->kind == ELI_DIAGRAM__KIND_TIMELINE) {
        eli_diagram__timeline_draw(dl, &view, e->text, &e->timeline);
    } else {
        e->hovered = -1;
        eli_vec2 mouse = eli_get_mouse_pos();
        eli_vec2 local = eli_make_vec2((mouse.x - view.origin.x) / scale,
                                       (mouse.y - view.origin.y) / scale);
        if (eli_is_window_hovered() && eli_is_mouse_hovering_rect(bmin, bmax, true))
            e->hovered = eli_diagram__flow_node_at(&e->flow, &e->layout, local);
        eli_diagram__flow_draw(dl, &view, e->text, &e->flow, &e->layout, e->hovered);
    }
    eli_draw_list_pop_clip_rect(dl);
    return true;
}

/**
 * eli_diagram_ex with a NUL-terminated text, the given size and no flags.
 *
 * Thread-safe: no  Reentrant: no
 */
static inline bool eli_diagram(const char *label, const char *text, eli_vec2 size)
{
    return eli_diagram_ex(label, text, text ? (int)strlen(text) : 0, size, ELI_DIAGRAM_NONE);
}

/**
 * Copy the errors of the diagram `label` (same window and id scope as its
 * eli_diagram call) into out[0..max).
 *
 * @return  The error count (may exceed max; 0 when the diagram is fine or unknown).
 *
 * Thread-safe: no  Reentrant: yes
 */
static inline int eli_diagram_errors(const char *label, eli_diagram_error *out, int max)
{
    const eli_diagram__entry *e = eli_diagram__cache_find(eli_get_id(label));
    if (e == NULL)
        return 0;
    for (int i = 0; out != NULL && i < max && i < e->errors.count; i++)
        out[i] = ELI_DIAGRAM__AT(e->errors, eli_diagram_error, i);
    return e->errors.count;
}

/**
 * The id of the flowchart node under the pointer in the diagram `label`'s last
 * draw, copied into buf (NUL-terminated, truncated to size).
 *
 * @return  false when no node is hovered.
 *
 * Thread-safe: no  Reentrant: yes
 */
static inline bool eli_diagram_hovered_node(const char *label, char *buf, size_t size)
{
    const eli_diagram__entry *e = eli_diagram__cache_find(eli_get_id(label));
    if (e == NULL || e->hovered < 0 || buf == NULL || size == 0 ||
        e->kind != ELI_DIAGRAM__KIND_FLOWCHART)
        return false;
    const eli_diagram__flow_node *n = &ELI_DIAGRAM__AT(e->flow.nodes, eli_diagram__flow_node,
                                                       e->hovered);
    snprintf(buf, size, "%.*s", n->id_len, e->text + n->id_off);
    return true;
}

#endif /* ELI_DIAGRAM_ELI_DIAGRAM_WIDGET_H */
