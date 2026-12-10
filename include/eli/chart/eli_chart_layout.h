/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_chart_layout.h
 * @brief Chart layout: measure the visible series, fit each axis (margins, log,
 *        categories, bars pinned at 0), and place the plot rect from the tick
 *        label sizes and the legend.
 *
 * @status Chart core.
 * @issues None
 * @todo None
 */
#ifndef ELI_CHART_ELI_CHART_LAYOUT_H
#define ELI_CHART_ELI_CHART_LAYOUT_H

#include "eli_chart_box.h"
#include "eli_chart_heatmap.h"
#include "eli_chart_line.h"
#include "eli_chart_scatter.h"

/* ---------------------------------------------------------------------------
 * Domain fitting
 * --------------------------------------------------------------------------- */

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
        if (s->kind == ELI_CHART__HEATMAP)
            continue;
        if (eli_chart__is_category_kind(s->kind)) {
            bool h = eli_chart__horizontal();
            eli_chart__measure_category_series(s, h ? ex : ey, h ? xlog : ylog);
            continue;
        }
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
 * padded axis (values) gets a 5% margin; an unpadded one (x of a line chart)
 * keeps the data range exactly unless it is degenerate or must include zero.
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
        eli_chart_scale_fit_linear(lo, hi, zero, out_lo, out_hi);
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

/**
 * ELI_CHART_AXIS_INCLUDE_ZERO when the axis is the value axis of visible bars
 * (bars start at 0, so 0 is pinned to the edge), else 0.
 */
static inline eli_chart_axis_flags eli_chart__bar_zero(bool x_axis)
{
    const eli_chart__state *c = &g_eli_chart;
    if (x_axis != eli_chart__horizontal())
        return ELI_CHART_AXIS_NONE;
    for (int k = 0; k < c->series_count; k++)
        if (c->series[k].kind == ELI_CHART__BARS && !c->series[k].hidden)
            return ELI_CHART_AXIS_INCLUDE_ZERO;
    return ELI_CHART_AXIS_NONE;
}

/** True when a visible series of the kind is in the chart. */
static inline bool eli_chart__has_kind(eli_chart__kind kind)
{
    const eli_chart__state *c = &g_eli_chart;
    for (int k = 0; k < c->series_count; k++)
        if (c->series[k].kind == kind && !c->series[k].hidden)
            return true;
    return false;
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

/**
 * Make the category axis (x, or y when horizontal) span [-0.5, count - 0.5]
 * with no numeric ticks; its labels are the category names. No-op without bar
 * or box series.
 */
static inline void eli_chart__category_axis(void)
{
    eli_chart__state *c = &g_eli_chart;
    int n = eli_chart__category_count();
    if (n <= 0)
        return;
    bool h = eli_chart__horizontal();
    double *lo = h ? &c->info.y_min : &c->info.x_min, *hi = h ? &c->info.y_max : &c->info.x_max;
    *lo = -0.5;
    *hi = (double)n - 0.5;
    (h ? &c->info.y_ticks : &c->info.x_ticks)->count = 0;
    if (h)
        c->y_flags &= ~ELI_CHART_AXIS_LOG;
    else
        c->x_flags &= ~ELI_CHART_AXIS_LOG;
}

/** Widest category label (0 without categories). */
static inline float eli_chart__category_label_width(void)
{
    return eli_chart__names_width(g_eli_chart.categories, eli_chart__category_count());
}

/**
 * Make both axes of a heatmap chart index its grid: x spans the columns, y the
 * rows with row 0 at the top. No numeric ticks; the labels are the names.
 */
static inline void eli_chart__heatmap_axes(bool x_axis)
{
    eli_chart__state *c = &g_eli_chart;
    const eli_chart__series *s = eli_chart__heatmap();
    if (s == NULL)
        return;
    if (x_axis) {
        c->info.x_min = -0.5;
        c->info.x_max = (double)s->cols - 0.5;
        c->info.x_ticks.count = 0;
        c->x_flags &= ~(ELI_CHART_AXIS_LOG | ELI_CHART_AXIS_INVERT);
    } else {
        c->info.y_min = -0.5;
        c->info.y_max = (double)s->rows - 0.5;
        c->info.y_ticks.count = 0;
        c->y_flags = (c->y_flags | ELI_CHART_AXIS_INVERT) & ~ELI_CHART_AXIS_LOG;
    }
}

/** Widest y tick label (category names when categories run along y). */
static inline float eli_chart__y_label_width(void)
{
    const eli_chart__state *c = &g_eli_chart;
    const eli_chart__series *hm = eli_chart__heatmap();
    if (hm != NULL)
        return eli_chart__names_width(hm->row_names, hm->rows);
    if (eli_chart__horizontal() && eli_chart__category_count() > 0)
        return eli_chart__category_label_width();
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
    eli_chart__fit_axis(&ey, c->y_set, c->y_lo, c->y_hi, c->y_flags | eli_chart__bar_zero(false),
                        eli_chart__tick_target(plot_h, 40.0f), true, &c->info.y_min,
                        &c->info.y_max, &c->info.y_ticks);
    if (eli_chart__horizontal())
        eli_chart__category_axis();
    eli_chart__heatmap_axes(false);

    float left = ELI_CHART_PAD + eli_chart__y_label_width() + 6.0f;
    eli_vec2 legend = eli_chart__legend_size();
    float right = ELI_CHART_PAD + text_h;
    if ((c->flags & ELI_CHART_LEGEND_OUTSIDE) && legend.x > 0.0f)
        right = ELI_CHART_PAD + legend.x + ELI_CHART_PAD;
    right = eli_max_f(right, eli_chart__colorbar_width());
    for (int pass = 0; pass < 2; pass++) {
        float plot_w = eli_max_f(c->frame.w - left - right, 1.0f);
        bool x_is_values = (eli_chart__horizontal() && eli_chart__category_count() > 0) ||
                           eli_chart__has_kind(ELI_CHART__SCATTER);
        eli_chart__fit_axis(&ex, c->x_set, c->x_lo, c->x_hi, c->x_flags | eli_chart__bar_zero(true),
                            eli_chart__tick_target(plot_w, 80.0f), x_is_values, &c->info.x_min,
                            &c->info.x_max, &c->info.x_ticks);
        if (!eli_chart__horizontal())
            eli_chart__category_axis();
        eli_chart__heatmap_axes(true);
        float spill = eli_chart__x_label_spill(plot_w) + ELI_CHART_PAD;
        if (spill <= right)
            break;
        right = spill;
    }
    float plot_w = eli_max_f(c->frame.w - left - right, 1.0f);
    c->plot = eli_make_rect(floorf(c->frame.x + left), floorf(c->frame.y + top),
                            floorf(plot_w), floorf(plot_h));
}

#endif /* ELI_CHART_ELI_CHART_LAYOUT_H */
