/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_chart_frame.h
 * @brief The chart frame: eli_chart_begin / eli_chart_end, axis setup, domain
 *        fitting, layout (margins from tick labels), grid, axes, the legend
 *        (click a row to hide a series), the hover readout and tooltip, and the
 *        info / hover queries.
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

#include "eli_chart_line.h"

#include "../widgets/eli_text_widgets.h"
#include "../widgets/eli_tooltip.h"
#include "../widgets/eli_widget_behavior.h"

/** Inner padding of the chart frame, in pixels. */
#define ELI_CHART_PAD 4.0f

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
 * Domain fitting
 * --------------------------------------------------------------------------- */

/** Running min/max of one axis. */
typedef struct eli_chart__extent {
    double lo, hi;
    bool any;
} eli_chart__extent;

/** Widen an extent by v when v is finite (and positive on a log axis). */
static inline void eli_chart__extent_add(eli_chart__extent *e, double v, bool log_axis)
{
    if (!isfinite(v) || (log_axis && !(v > 0.0)))
        return;
    if (!e->any || v < e->lo) e->lo = v;
    if (!e->any || v > e->hi) e->hi = v;
    e->any = true;
}

/** Measure every visible series and reference line. */
static inline void eli_chart__measure(eli_chart__extent *ex, eli_chart__extent *ey)
{
    const eli_chart__state *c = &g_eli_chart;
    bool xlog = (c->x_flags & ELI_CHART_AXIS_LOG) != 0;
    bool ylog = (c->y_flags & ELI_CHART_AXIS_LOG) != 0;
    for (int k = 0; k < c->series_count; k++) {
        const eli_chart__series *s = &c->series[k];
        if (s->hidden)
            continue;
        for (int i = 0; i < s->count; i++) {
            double y = eli_chart__sample_y(s, i);
            bool band_ok = s->kind == ELI_CHART__BAND && isfinite(s->lo[i]) && isfinite(s->hi[i]);
            if (!isfinite(y) && !band_ok)
                continue;
            eli_chart__extent_add(ex, eli_chart__sample_x(s, i), xlog);
            eli_chart__extent_add(ey, y, ylog);
            if (band_ok) {
                eli_chart__extent_add(ey, s->lo[i], ylog);
                eli_chart__extent_add(ey, s->hi[i], ylog);
            }
        }
    }
    for (int i = 0; i < c->ref_count; i++)
        eli_chart__extent_add(c->refs[i].vertical ? ex : ey, c->refs[i].value,
                              c->refs[i].vertical ? xlog : ylog);
}

/**
 * Resolve one axis' domain and ticks from its extent, flags and plot length. A
 * padded axis (y) widens to whole ticks; an unpadded one (x) keeps the data
 * range exactly unless it is degenerate or must include zero.
 */
static inline void eli_chart__fit_axis(const eli_chart__extent *e, bool set, double set_lo,
                                       double set_hi, eli_chart_axis_flags flags, int target,
                                       bool pad, double *out_lo, double *out_hi,
                                       eli_chart_ticks *ticks)
{
    bool log_axis = (flags & ELI_CHART_AXIS_LOG) != 0;
    bool zero = (flags & ELI_CHART_AXIS_INCLUDE_ZERO) != 0;
    double lo = e->any ? e->lo : (log_axis ? 1.0 : 0.0);
    double hi = e->any ? e->hi : (log_axis ? 10.0 : 1.0);
    if (set) {
        *out_lo = set_lo;
        *out_hi = set_hi;
    } else if (log_axis) {
        eli_chart_scale_fit_log(lo, hi, out_lo, out_hi);
    } else if (!pad && hi > lo && !zero) {
        *out_lo = lo;
        *out_hi = hi;
    } else {
        eli_chart_scale_fit_linear(lo, hi, target, zero, out_lo, out_hi);
    }
    if (log_axis && !(*out_lo > 0.0))
        eli_chart_scale_fit_log(1.0, 10.0, out_lo, out_hi);
    ticks->count = 0;
    if (flags & ELI_CHART_AXIS_NO_TICKS)
        return;
    if (log_axis)
        eli_chart_scale_ticks_log(*out_lo, *out_hi, target, ticks);
    else
        eli_chart_scale_ticks_linear(*out_lo, *out_hi, target, ticks);
}

/** Tick count wanted for an axis of the given pixel length. */
static inline int eli_chart__tick_target(float length, float per_tick)
{
    int t = (int)(length / per_tick);
    return t < 2 ? 2 : (t > 8 ? 8 : t);
}

/* ---------------------------------------------------------------------------
 * Layout
 * --------------------------------------------------------------------------- */

/** Legend box size for the visible-or-hidden listed series (0 when none). */
static inline eli_vec2 eli_chart__legend_size(void)
{
    const eli_chart__state *c = &g_eli_chart;
    float w = 0.0f;
    int rows = 0;
    for (int k = 0; k < c->series_count; k++) {
        const eli_chart__series *s = &c->series[k];
        if (s->flags & ELI_CHART_SERIES_NO_LEGEND)
            continue;
        eli_vec2 ts = eli_calc_text_size(s->label, eli_find_rendered_text_end(s->label, NULL));
        w = eli_max_f(w, ts.x);
        rows++;
    }
    if (rows == 0 || (c->flags & ELI_CHART_NO_LEGEND))
        return eli_make_vec2(0.0f, 0.0f);
    float row_h = eli_get_text_line_height() + 2.0f;
    return eli_make_vec2(w + 8.0f + 3.0f * ELI_CHART_PAD, (float)rows * row_h + ELI_CHART_PAD);
}

/** Widest y tick label. */
static inline float eli_chart__y_label_width(void)
{
    const eli_chart__state *c = &g_eli_chart;
    float w = 0.0f;
    char buf[32];
    for (int i = 0; i < c->info.y_ticks.count; i++) {
        if (!c->info.y_ticks.major[i])
            continue;
        eli_chart_scale_format_tick(c->info.y_ticks.value[i], &c->info.y_ticks, c->y_flags, buf,
                                    sizeof(buf));
        w = eli_max_f(w, eli_calc_text_size(buf, NULL).x);
    }
    return w;
}

/**
 * How far the last x tick label reaches past the plot's right edge, for a plot
 * of the given width (labels are centred on their tick).
 */
static inline float eli_chart__x_label_spill(float plot_w)
{
    const eli_chart__state *c = &g_eli_chart;
    const eli_chart_ticks *t = &c->info.x_ticks;
    char buf[32];
    for (int i = t->count - 1; i >= 0; i--) {
        if (!t->major[i])
            continue;
        double u = eli_chart_scale_to_unit(t->value[i], c->info.x_min, c->info.x_max,
                                           (c->x_flags & ELI_CHART_AXIS_LOG) != 0);
        if (c->x_flags & ELI_CHART_AXIS_INVERT)
            u = 1.0 - u;
        eli_chart_scale_format_tick(t->value[i], t, c->x_flags, buf, sizeof(buf));
        float half = eli_calc_text_size(buf, NULL).x * 0.5f;
        return eli_max_f(0.0f, (float)(u * (double)plot_w) + half - plot_w);
    }
    return 0.0f;
}

/**
 * Fit both domains and place the plot rect: vertical margins first (fixed by the
 * font), then the y ticks for that height, then the left margin from the widest
 * y label, then the x ticks for the remaining width.
 */
static inline void eli_chart__layout(void)
{
    eli_chart__state *c = &g_eli_chart;
    eli_chart__extent ex = {0}, ey = {0};
    eli_chart__measure(&ex, &ey);
    float text_h = eli_get_text_line_height();
    bool has_x = c->x_label && c->x_label[0], has_y = c->y_label && c->y_label[0];
    float top = ELI_CHART_PAD + text_h * 0.5f + (has_y ? text_h + 2.0f : 0.0f);
    float bottom = ELI_CHART_PAD + text_h + 4.0f + (has_x ? text_h + 2.0f : 0.0f);
    float plot_h = eli_max_f(c->frame.h - top - bottom, 1.0f);
    eli_chart__fit_axis(&ey, c->y_set, c->y_lo, c->y_hi, c->y_flags,
                        eli_chart__tick_target(plot_h, 40.0f), true, &c->info.y_min,
                        &c->info.y_max, &c->info.y_ticks);

    float left = ELI_CHART_PAD + eli_chart__y_label_width() + 6.0f;
    eli_vec2 legend = eli_chart__legend_size();
    float right = ELI_CHART_PAD + text_h;
    if ((c->flags & ELI_CHART_LEGEND_OUTSIDE) && legend.x > 0.0f)
        right = ELI_CHART_PAD + legend.x + ELI_CHART_PAD;
    for (int pass = 0; pass < 2; pass++) {
        float plot_w = eli_max_f(c->frame.w - left - right, 1.0f);
        eli_chart__fit_axis(&ex, c->x_set, c->x_lo, c->x_hi, c->x_flags,
                            eli_chart__tick_target(plot_w, 80.0f), false, &c->info.x_min,
                            &c->info.x_max, &c->info.x_ticks);
        float spill = eli_chart__x_label_spill(plot_w) + ELI_CHART_PAD;
        if (spill <= right)
            break;
        right = spill;
    }
    float plot_w = eli_max_f(c->frame.w - left - right, 1.0f);
    c->plot = eli_make_rect(floorf(c->frame.x + left), floorf(c->frame.y + top),
                            floorf(plot_w), floorf(plot_h));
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
        c->info.drawn_points[k] = (s->kind == ELI_CHART__BAND) ? eli_chart__emit_band(dl, s)
                                                                : eli_chart__emit_line(dl, s);
    }
    eli_chart__emit_refs(dl);
    eli_draw_list_pop_clip_rect(dl);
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
    bool outside = (c->flags & ELI_CHART_LEGEND_OUTSIDE) != 0;
    float x = outside ? c->plot.x + c->plot.w + ELI_CHART_PAD
                      : c->plot.x + c->plot.w - size.x - ELI_CHART_PAD;
    float y = c->plot.y + ELI_CHART_PAD;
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

/** Fill the hover readout from the pointer (inside the plot, chart item hovered). */
static inline void eli_chart__update_hover(void)
{
    eli_chart__state *c = &g_eli_chart;
    eli_chart_hover *h = &c->hover;
    h->valid = false;
    h->count = 0;
    bool inside = c->mouse.x >= c->plot.x && c->mouse.x < c->plot.x + c->plot.w &&
                  c->mouse.y >= c->plot.y && c->mouse.y < c->plot.y + c->plot.h;
    if (!c->hovered || !inside)
        return;
    for (int k = 0; k < c->series_count; k++) {
        const eli_chart__series *s = &c->series[k];
        int i = s->hidden ? -1 : eli_chart__nearest_index(s, c->mouse.x);
        if (i < 0)
            continue;
        eli_chart_hover_item *it = &h->items[h->count++];
        it->series = k;
        it->label = s->label;
        it->index = i;
        it->x = eli_chart__sample_x(s, i);
        it->y = eli_chart__sample_y(s, i);
        it->has_band = s->kind == ELI_CHART__BAND;
        it->lo = it->has_band ? s->lo[i] : NAN;
        it->hi = it->has_band ? s->hi[i] : NAN;
    }
    if (h->count > 0) {
        h->valid = true;
        h->x = h->items[0].x;
    }
}

/** Crosshair and point marks for the hover, then the tooltip window. */
static inline void eli_chart__draw_hover(eli_draw_list *dl)
{
    const eli_chart__state *c = &g_eli_chart;
    const eli_chart_hover *h = &c->hover;
    if (!h->valid)
        return;
    float px = floorf(eli_chart__x_px(h->x)) + 0.5f;
    eli_draw_list_add_line(dl, eli_make_vec2(px, c->plot.y),
                           eli_make_vec2(px, c->plot.y + c->plot.h),
                           eli_get_color_u32(ELI_COL_TEXT_DISABLED, 0.6f), 1.0f);
    for (int k = 0; k < h->count; k++) {
        const eli_chart_hover_item *it = &h->items[k];
        float x = eli_chart__x_px(it->x), y = eli_chart__y_px(it->y);
        if (!isfinite(x) || !isfinite(y))
            continue;
        eli_draw_list_add_rect_filled(dl, eli_make_vec2(x - 2.5f, y - 2.5f),
                                      eli_make_vec2(x + 2.5f, y + 2.5f),
                                      c->series[it->series].color, 0.0f,
                                      ELI_DRAW_ROUND_CORNERS_NONE);
    }
    if (c->flags & ELI_CHART_NO_TOOLTIP)
        return;
    eli_begin_tooltip();
    eli_text("x %.6g", h->x);
    for (int k = 0; k < h->count; k++) {
        const eli_chart_hover_item *it = &h->items[k];
        eli_vec4 col = eli_color_convert_u32_to_float4(c->series[it->series].color);
        int len = (int)(eli_find_rendered_text_end(it->label, NULL) - it->label);
        if (it->has_band)
            eli_text_colored(col, "%.*s %.6g [%.6g, %.6g]", len, it->label, it->y, it->lo,
                             it->hi);
        else
            eli_text_colored(col, "%.*s %.6g", len, it->label, it->y);
    }
    eli_end_tooltip();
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
