/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_chart_frame.h
 * @brief The chart frame: eli_chart_begin / eli_chart_end, axis setup, grid,
 *        axes and labels, series dispatch, the legend (click a row to hide a
 *        series), and the info / hover queries. Layout is in eli_chart_layout.h,
 *        hover in eli_chart_hover.h.
 *
 * eli_chart_end does all the work, so the first frame is already fitted and the
 * output depends only on the inputs, the hidden bits and the mouse.
 *
 * @status Chart core.
 * @issues None
 * @todo None
 */
#ifndef ELI_CHART_ELI_CHART_FRAME_H
#define ELI_CHART_ELI_CHART_FRAME_H

#include "eli_chart_hover.h"
#include "eli_chart_layout.h"

#include "../widgets/eli_widget_behavior.h"

/* ---------------------------------------------------------------------------
 * Begin and setup
 * --------------------------------------------------------------------------- */

/**
 * Start a chart at the cursor. Record series with the eli_chart_* calls, then
 * call eli_chart_end. Returns false (record nothing, skip eli_chart_end) when
 * the chart is clipped, the window skips items, or a chart is already open.
 *
 * @param label  Id label (the chart draws no caption from it).
 * @param size   Item size; 0 components take the item width / 12 text lines.
 * @param flags  eli_chart_flags.
 * @return       true when the chart is open.
 *
 * Thread-safe: no  Reentrant: no
 */
static inline bool eli_chart_begin(const char *label, eli_vec2 size, eli_chart_flags flags)
{
    eli_context *ctx = eli_get_current_context();
    eli_chart__state *c = &g_eli_chart;
    if (ctx == NULL || ctx->current_window == NULL || ctx->current_window->skip_items || c->active)
        return false;
    eli_window *win = ctx->current_window;
    float default_h = eli_get_text_line_height_with_spacing() * 12.0f;
    eli_vec2 sz = eli_calc_item_size(size, eli_calc_item_width(), default_h);
    eli_rect bb = eli_make_rect(win->cursor_pos.x, win->cursor_pos.y, sz.x, sz.y);
    eli_id id = eli_get_id(label);
    eli_item_size(sz, ctx->style.frame_padding.y);
    if (!eli_item_add(id, bb, 0))
        return false;

    memset(&c->info, 0, sizeof(c->info));
    memset(&c->hover, 0, sizeof(c->hover));
    c->active = true;
    c->id = id;
    c->flags = flags;
    c->frame = bb;
    c->x_label = c->y_label = NULL;
    c->x_flags = c->y_flags = ELI_CHART_AXIS_NONE;
    c->x_set = c->y_set = false;
    c->series_count = c->dropped = c->palette_next = c->ref_count = 0;
    c->categories = NULL;
    c->category_count = c->slot_count = 0;
    c->hovered = false;
    c->pressed = eli_button_behavior(bb, id, &c->hovered, NULL, 0);
    c->mouse = eli_get_mouse_pos();
    return true;
}

/**
 * Name the axes and set their flags. Call after eli_chart_begin.
 *
 * @param x_label  Caption under the x axis (NULL or "" = none).
 * @param y_label  Caption above the y axis (NULL or "" = none).
 * @param x_flags  eli_chart_axis_flags for x.
 * @param y_flags  eli_chart_axis_flags for y.
 *
 * Thread-safe: no  Reentrant: no
 */
static inline void eli_chart_axes(const char *x_label, const char *y_label,
                                  eli_chart_axis_flags x_flags, eli_chart_axis_flags y_flags)
{
    eli_chart__state *c = &g_eli_chart;
    if (!c->active)
        return;
    c->x_label = x_label;
    c->y_label = y_label;
    c->x_flags = x_flags;
    c->y_flags = y_flags;
}

/** Fix the x domain to [lo, hi] instead of fitting it (ignored unless lo < hi). */
static inline void eli_chart_set_x_domain(double lo, double hi)
{
    eli_chart__state *c = &g_eli_chart;
    if (!c->active || !(hi > lo))
        return;
    c->x_set = true;
    c->x_lo = lo;
    c->x_hi = hi;
}

/** Fix the y domain to [lo, hi] instead of fitting it (ignored unless lo < hi). */
static inline void eli_chart_set_y_domain(double lo, double hi)
{
    eli_chart__state *c = &g_eli_chart;
    if (!c->active || !(hi > lo))
        return;
    c->y_set = true;
    c->y_lo = lo;
    c->y_hi = hi;
}

/* ---------------------------------------------------------------------------
 * Axes and grid
 * --------------------------------------------------------------------------- */

/** Grid lines and tick labels of one axis. */
static inline void eli_chart__draw_axis(eli_draw_list *dl, bool vertical)
{
    const eli_chart__state *c = &g_eli_chart;
    const eli_chart_ticks *t = vertical ? &c->info.y_ticks : &c->info.x_ticks;
    eli_chart_axis_flags flags = vertical ? c->y_flags : c->x_flags;
    eli_col32 grid = eli_get_color_u32(ELI_COL_CHART_GRID, 1.0f);
    eli_col32 minor = eli_get_color_u32(ELI_COL_CHART_GRID, 0.5f);
    eli_col32 text = eli_get_color_u32(ELI_COL_TEXT_DISABLED, 1.0f);
    float x0 = c->plot.x, x1 = c->plot.x + c->plot.w, y0 = c->plot.y, y1 = c->plot.y + c->plot.h;
    char buf[32];
    for (int i = 0; i < t->count; i++) {
        float p = vertical ? eli_chart__y_px(t->value[i]) : eli_chart__x_px(t->value[i]);
        if (!isfinite(p))
            continue;
        p = floorf(p) + 0.5f;
        if (!(c->flags & ELI_CHART_NO_GRID)) {
            eli_vec2 a = vertical ? eli_make_vec2(x0, p) : eli_make_vec2(p, y0);
            eli_vec2 b = vertical ? eli_make_vec2(x1, p) : eli_make_vec2(p, y1);
            eli_draw_list_add_line(dl, a, b, t->major[i] ? grid : minor, 1.0f);
        }
        if (!t->major[i])
            continue;
        eli_chart_scale_format_tick(t->value[i], t, flags, buf, sizeof(buf));
        eli_vec2 ts = eli_calc_text_size(buf, NULL);
        eli_vec2 at = vertical ? eli_make_vec2(x0 - 6.0f - ts.x, p - ts.y * 0.5f)
                               : eli_make_vec2(p - ts.x * 0.5f, y1 + 3.0f);
        eli_draw_list_add_text(dl, eli_make_vec2(floorf(at.x), floorf(at.y)), text, buf, NULL);
    }
}

/** Names along an axis at positions 0..n-1, thinned so they do not overlap. */
static inline void eli_chart__draw_names(eli_draw_list *dl, bool vertical,
                                         const char *const *names, int n)
{
    const eli_chart__state *c = &g_eli_chart;
    if (n <= 0)
        return;
    float slot = vertical ? fabsf(eli_chart__y_px(1.0) - eli_chart__y_px(0.0))
                          : fabsf(eli_chart__x_px(1.0) - eli_chart__x_px(0.0));
    float need = vertical ? eli_get_text_line_height() + 2.0f
                          : eli_chart__names_width(names, n) + 8.0f;
    int stride = slot > 0.0f ? (int)ceilf(need / slot) : 1;
    eli_col32 text = eli_get_color_u32(ELI_COL_TEXT_DISABLED, 1.0f);
    char buf[16];
    for (int i = 0; i < n; i += (stride < 1 ? 1 : stride)) {
        const char *label = eli_chart__axis_name(names, n, i, buf, sizeof(buf));
        eli_vec2 ts = eli_calc_text_size(label, NULL);
        float p = vertical ? eli_chart__y_px((double)i) : eli_chart__x_px((double)i);
        eli_vec2 at = vertical ? eli_make_vec2(c->plot.x - 6.0f - ts.x, p - ts.y * 0.5f)
                               : eli_make_vec2(p - ts.x * 0.5f, c->plot.y + c->plot.h + 3.0f);
        eli_draw_list_add_text(dl, eli_make_vec2(floorf(at.x), floorf(at.y)), text, label, NULL);
    }
}

/** Category or heatmap names on their axes, and the heatmap's colour bar. */
static inline void eli_chart__draw_axis_names(eli_draw_list *dl)
{
    const eli_chart__series *hm = eli_chart__heatmap();
    if (hm != NULL) {
        eli_chart__draw_names(dl, true, hm->row_names, hm->rows);
        eli_chart__draw_names(dl, false, hm->col_names, hm->cols);
        eli_chart__draw_colorbar(dl);
        return;
    }
    eli_chart__draw_names(dl, eli_chart__horizontal(), g_eli_chart.categories,
                          eli_chart__category_count());
}

/** Plot background, border, grid, tick labels and axis captions. */
static inline void eli_chart__draw_frame(eli_draw_list *dl)
{
    const eli_chart__state *c = &g_eli_chart;
    eli_vec2 pmin = eli_make_vec2(c->plot.x, c->plot.y);
    eli_vec2 pmax = eli_make_vec2(c->plot.x + c->plot.w, c->plot.y + c->plot.h);
    if (!(c->flags & ELI_CHART_NO_FRAME))
        eli_draw_list_add_rect_filled(dl, pmin, pmax, eli_get_color_u32(ELI_COL_FRAME_BG, 1.0f),
                                      0.0f, ELI_DRAW_ROUND_CORNERS_NONE);
    eli_chart__draw_axis(dl, true);
    eli_chart__draw_axis(dl, false);
    eli_chart__draw_axis_names(dl);
    eli_draw_list_add_rect(dl, pmin, pmax, eli_get_color_u32(ELI_COL_BORDER, 1.0f), 0.0f,
                           ELI_DRAW_ROUND_CORNERS_NONE, 1.0f);
    eli_col32 text = eli_get_color_u32(ELI_COL_TEXT, 1.0f);
    float text_h = eli_get_text_line_height();
    if (c->x_label && c->x_label[0]) {
        eli_vec2 ts = eli_calc_text_size(c->x_label, NULL);
        eli_vec2 at = eli_make_vec2(floorf(c->plot.x + (c->plot.w - ts.x) * 0.5f),
                                    pmax.y + text_h + 6.0f);
        eli_draw_list_add_text(dl, at, text, c->x_label, NULL);
    }
    if (c->y_label && c->y_label[0])
        eli_draw_list_add_text(dl, eli_make_vec2(c->frame.x + ELI_CHART_PAD,
                                                 c->frame.y + ELI_CHART_PAD),
                               text, c->y_label, NULL);
}

/* ---------------------------------------------------------------------------
 * Series, legend, hover
 * --------------------------------------------------------------------------- */

/** Draw every visible series in record order, clipped to the plot. */
static inline void eli_chart__draw_series(eli_draw_list *dl)
{
    eli_chart__state *c = &g_eli_chart;
    eli_draw_list_push_clip_rect(dl, eli_make_vec2(c->plot.x, c->plot.y),
                                 eli_make_vec2(c->plot.x + c->plot.w, c->plot.y + c->plot.h), true);
    for (int k = 0; k < c->series_count; k++) {
        const eli_chart__series *s = &c->series[k];
        c->info.hidden[k] = s->hidden;
        if (s->hidden)
            continue;
        if (s->kind == ELI_CHART__SCATTER)
            c->info.drawn_points[k] = eli_chart__emit_scatter(dl, s);
        else if (s->kind == ELI_CHART__HEATMAP)
            c->info.drawn_points[k] = eli_chart__emit_heatmap(dl, s);
        else if (s->kind == ELI_CHART__BARS)
            c->info.drawn_points[k] = eli_chart__emit_bars(dl, s);
        else if (s->kind == ELI_CHART__BOX)
            c->info.drawn_points[k] = eli_chart__emit_box(dl, s, k);
        else if (s->kind == ELI_CHART__BAND)
            c->info.drawn_points[k] = eli_chart__emit_band(dl, s);
        else
            c->info.drawn_points[k] = eli_chart__emit_line(dl, s);
    }
    eli_chart__emit_refs(dl);
    eli_draw_list_pop_clip_rect(dl);
}

/** Add to counts[k] each point p that falls in candidate rect k. */
static inline void eli_chart__count_in(const eli_rect *rects, int *counts, eli_vec2 p)
{
    if (!isfinite(p.x) || !isfinite(p.y))
        return;
    for (int k = 0; k < 4; k++)
        if (p.x >= rects[k].x && p.x < rects[k].x + rects[k].w && p.y >= rects[k].y &&
            p.y < rects[k].y + rects[k].h)
            counts[k]++;
}

/** Add to counts[k] when the box a..b (any corner order) overlaps candidate rect k. */
static inline void eli_chart__count_overlap(const eli_rect *rects, int *counts, eli_vec2 a,
                                            eli_vec2 b)
{
    if (!isfinite(a.x) || !isfinite(a.y) || !isfinite(b.x) || !isfinite(b.y))
        return;
    float x0 = fminf(a.x, b.x), x1 = fmaxf(a.x, b.x), y0 = fminf(a.y, b.y), y1 = fmaxf(a.y, b.y);
    for (int k = 0; k < 4; k++)
        if (x0 < rects[k].x + rects[k].w && rects[k].x < x1 && y0 < rects[k].y + rects[k].h &&
            rects[k].y < y1)
            counts[k]++;
}

/** Count the drawn data of every visible series under each candidate rect. */
static inline void eli_chart__count_legend_cover(const eli_rect *rects, int *counts)
{
    const eli_chart__state *c = &g_eli_chart;
    for (int k = 0; k < c->series_count; k++) {
        const eli_chart__series *s = &c->series[k];
        if (s->hidden || s->kind == ELI_CHART__HEATMAP)
            continue;
        bool per_category = eli_chart__is_category_kind(s->kind);
        int n = per_category ? eli_chart__category_count() : s->count;
        int stride = n > 4096 ? n / 4096 : 1;
        for (int i = 0; i < n; i += stride) {
            if (s->kind == ELI_CHART__BARS && i < s->count) {
                float cat = eli_chart__slot_center(i, s->slot);
                float half = eli_chart__slot_width() * 0.5f;
                eli_vec2 a = eli_chart__at(cat - half, eli_chart__val_px(s->ys[i]));
                eli_vec2 b = eli_chart__at(cat + half, eli_chart__bar_base_px());
                eli_chart__count_overlap(rects, counts, a, b);
            } else if (!per_category) {
                eli_vec2 p = eli_make_vec2(eli_chart__x_px(eli_chart__sample_x(s, i)),
                                           eli_chart__y_px(eli_chart__sample_y(s, i)));
                eli_chart__count_in(rects, counts, p);
            }
        }
    }
}

/**
 * Top-left of the legend: right of the plot with ELI_CHART_LEGEND_OUTSIDE, else
 * the inside corner (top-right, top-left, bottom-right, bottom-left, in that
 * order of preference) that covers the fewest drawn data points.
 */
static inline eli_vec2 eli_chart__legend_origin(eli_vec2 size)
{
    const eli_chart__state *c = &g_eli_chart;
    float l = c->plot.x + ELI_CHART_PAD, r = c->plot.x + c->plot.w - size.x - ELI_CHART_PAD;
    float t = c->plot.y + ELI_CHART_PAD, b = c->plot.y + c->plot.h - size.y - ELI_CHART_PAD;
    if (c->flags & ELI_CHART_LEGEND_OUTSIDE)
        return eli_make_vec2(c->plot.x + c->plot.w + ELI_CHART_PAD, t);
    eli_rect rects[4] = { eli_make_rect(r, t, size.x, size.y),
                          eli_make_rect(l, t, size.x, size.y),
                          eli_make_rect(r, b, size.x, size.y),
                          eli_make_rect(l, b, size.x, size.y) };
    int counts[4] = { 0, 0, 0, 0 };
    eli_chart__count_legend_cover(rects, counts);
    int best = 0;
    for (int k = 1; k < 4; k++)
        if (counts[k] < counts[best])
            best = k;
    return eli_make_vec2(rects[best].x, rects[best].y);
}

/**
 * Draw the legend; a click on a row (the chart item was pressed there this
 * frame) flips that series' hidden bit in the window storage for next frame.
 */
static inline void eli_chart__draw_legend(eli_draw_list *dl)
{
    eli_chart__state *c = &g_eli_chart;
    eli_vec2 size = eli_chart__legend_size();
    if (size.x <= 0.0f)
        return;
    eli_vec2 origin = eli_chart__legend_origin(size);
    float x = origin.x, y = origin.y;
    c->info.legend = eli_make_rect(x, y, size.x, size.y);
    eli_draw_list_add_rect_filled(dl, eli_make_vec2(x, y), eli_make_vec2(x + size.x, y + size.y),
                                  eli_get_color_u32(ELI_COL_WINDOW_BG, 0.85f), 0.0f,
                                  ELI_DRAW_ROUND_CORNERS_NONE);
    float row_h = eli_get_text_line_height() + 2.0f;
    float ry = y + ELI_CHART_PAD * 0.5f;
    eli_storage *st = eli_chart__storage();
    for (int k = 0; k < c->series_count; k++) {
        const eli_chart__series *s = &c->series[k];
        if (s->flags & ELI_CHART_SERIES_NO_LEGEND)
            continue;
        eli_vec2 sw0 = eli_make_vec2(x + ELI_CHART_PAD, floorf(ry + (row_h - 8.0f) * 0.5f));
        eli_vec2 sw1 = eli_make_vec2(sw0.x + 8.0f, sw0.y + 8.0f);
        if (s->hidden)
            eli_draw_list_add_rect(dl, sw0, sw1, s->color, 0.0f, ELI_DRAW_ROUND_CORNERS_NONE,
                                   1.0f);
        else
            eli_draw_list_add_rect_filled(dl, sw0, sw1, s->color, 0.0f,
                                          ELI_DRAW_ROUND_CORNERS_NONE);
        eli_col32 tc = eli_get_color_u32(s->hidden ? ELI_COL_TEXT_DISABLED : ELI_COL_TEXT, 1.0f);
        eli_draw_list_add_text(dl, eli_make_vec2(sw1.x + ELI_CHART_PAD, ry + 1.0f), tc, s->label,
                               eli_find_rendered_text_end(s->label, NULL));
        bool in_row = c->mouse.x >= x && c->mouse.x < x + size.x && c->mouse.y >= ry &&
                      c->mouse.y < ry + row_h;
        if (c->pressed && in_row)
            eli_storage_set_bool(st, s->legend_key, !s->hidden);
        ry += row_h;
    }
}

/* ---------------------------------------------------------------------------
 * End and queries
 * --------------------------------------------------------------------------- */

/**
 * Finish the chart opened by eli_chart_begin: fit, lay out and draw it, update
 * the hover and the legend toggles. Call only when eli_chart_begin returned true.
 *
 * Thread-safe: no  Reentrant: no
 */
static inline void eli_chart_end(void)
{
    eli_chart__state *c = &g_eli_chart;
    if (!c->active)
        return;
    c->active = false;
    eli_draw_list *dl = eli_get_window_draw_list();
    eli_chart__layout();
    c->info.frame = c->frame;
    c->info.plot = c->plot;
    c->info.x_flags = c->x_flags;
    c->info.y_flags = c->y_flags;
    c->info.series_count = c->series_count;
    c->info.dropped_series = c->dropped;
    if (dl == NULL)
        return;
    eli_chart__draw_frame(dl);
    eli_chart__draw_series(dl);
    eli_chart__update_hover();
    eli_chart__draw_legend(dl);
    eli_chart__draw_hover(dl);
}

/**
 * Geometry, domains and ticks of the last finished chart.
 *
 * @param out  Receives the info (non-NULL).
 * @return     false when no chart has finished since the last begin.
 *
 * Thread-safe: no  Reentrant: yes
 */
static inline bool eli_chart_get_info(eli_chart_info *out)
{
    if (out == NULL || g_eli_chart.active)
        return false;
    *out = g_eli_chart.info;
    return true;
}

/**
 * The hover readout of the last finished chart: per series, the sample nearest
 * the pointer's x. out->valid is false when the pointer was outside the plot.
 *
 * @param out  Receives the readout (non-NULL).
 * @return     out->valid.
 *
 * Thread-safe: no  Reentrant: yes
 */
static inline bool eli_chart_get_hover(eli_chart_hover *out)
{
    if (out == NULL || g_eli_chart.active)
        return false;
    *out = g_eli_chart.hover;
    return out->valid;
}

#endif /* ELI_CHART_ELI_CHART_FRAME_H */
