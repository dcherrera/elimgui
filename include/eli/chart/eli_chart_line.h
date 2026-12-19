/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_chart_line.h
 * @brief Line charts: eli_chart_line (array or getter), eli_chart_line_band
 *        (min-max band plus its mean), eli_chart_line_delta (a series against a
 *        reference), and the horizontal / vertical reference lines. The record
 *        calls go between eli_chart_begin and eli_chart_end; the emitters run
 *        inside eli_chart_end.
 *
 * Non-finite samples are gaps. Samples should be in increasing x: decimation
 * reduces long runs to at most two points per pixel column.
 *
 * @status Chart core.
 * @issues None
 * @todo None
 */
#ifndef ELI_CHART_ELI_CHART_LINE_H
#define ELI_CHART_ELI_CHART_LINE_H

#include "eli_chart_decimate.h"
#include "eli_chart_palette.h"
#include "eli_chart_state.h"

#include "../draw/eli_draw.h"
#include "../font/eli_font.h"
#include "../id/eli_id.h"

/** Default stroke width of a series and of a baseline series. */
#define ELI_CHART_LINE_THICKNESS     1.5f
#define ELI_CHART_BASELINE_THICKNESS 2.0f

/* ---------------------------------------------------------------------------
 * Recording
 * --------------------------------------------------------------------------- */

/**
 * Claim the next series slot and resolve its colour, width and hidden bit.
 * NULL when no chart is open, the label is NULL, or the pool is full (counted).
 */
static inline eli_chart__series *eli_chart__record(eli_chart__kind kind, const char *label,
                                                   int count, const eli_chart_line_style *style)
{
    eli_chart__state *c = &g_eli_chart;
    if (!c->active || label == NULL || count < 0)
        return NULL;
    if (c->series_count >= ELI_CHART_MAX_SERIES) {
        c->dropped++;
        return NULL;
    }
    eli_chart__series *s = &c->series[c->series_count++];
    memset(s, 0, sizeof(*s));
    s->kind = kind;
    s->label = label;
    s->count = count;
    s->flags = style ? style->flags : ELI_CHART_SERIES_NONE;
    bool baseline = (s->flags & ELI_CHART_SERIES_BASELINE) != 0;
    if (style != NULL && style->color != 0)
        s->color = style->color;
    else if (baseline)
        s->color = eli_get_color_u32(ELI_COL_CHART_BASELINE, 1.0f);
    else
        s->color = eli_chart_series_color(c->palette_next++);
    s->thickness = (style != NULL && style->thickness > 0.0f) ? style->thickness
                   : (baseline ? ELI_CHART_BASELINE_THICKNESS : ELI_CHART_LINE_THICKNESS);
    s->legend_key = eli_hash_str(label, c->id);
    s->hidden = eli_storage_get_bool(eli_chart__storage(), s->legend_key, false);
    return s;
}

/**
 * Add a line series. Call between eli_chart_begin and eli_chart_end; the arrays
 * are read in eli_chart_end and must stay valid until then.
 *
 * @param label   Legend label ("##" hides the rest; also keys the legend toggle).
 * @param xs      x values (NULL = 0..count-1), increasing.
 * @param ys      y values (non-finite = gap).
 * @param count   Number of samples.
 * @param style   Look, or NULL for the defaults.
 *
 * Thread-safe: no  Reentrant: no
 */
static inline void eli_chart_line(const char *label, const double *xs, const double *ys,
                                  int count, const eli_chart_line_style *style)
{
    if (ys == NULL)
        return;
    eli_chart__series *s = eli_chart__record(ELI_CHART__LINE, label, count, style);
    if (s == NULL)
        return;
    s->xs = xs;
    s->ys = ys;
}

/**
 * Add a line series whose y values come from a getter, called in eli_chart_end
 * as getter(data, i) for i in [0, count). data must stay valid until then.
 *
 * Thread-safe: no  Reentrant: no
 */
static inline void eli_chart_line_fn(const char *label, const double *xs,
                                     double (*getter)(void *data, int idx), void *data,
                                     int count, const eli_chart_line_style *style)
{
    if (getter == NULL)
        return;
    eli_chart__series *s = eli_chart__record(ELI_CHART__LINE, label, count, style);
    if (s == NULL)
        return;
    s->xs = xs;
    s->getter = getter;
    s->getter_data = data;
}

/**
 * Add a band series: a translucent lo..hi band (quads between consecutive valid
 * steps) and, when mean is non-NULL, the mean line on top. A step is valid when
 * lo and hi are finite and lo <= hi (and positive on a log y axis).
 *
 * @param label   Legend label.
 * @param xs      x values (NULL = 0..count-1), increasing.
 * @param mean    Line values, or NULL for the band alone.
 * @param lo      Band lower bounds (non-NULL).
 * @param hi      Band upper bounds (non-NULL).
 * @param count   Number of samples.
 * @param style   Look, or NULL.
 *
 * Thread-safe: no  Reentrant: no
 */
static inline void eli_chart_line_band(const char *label, const double *xs, const double *mean,
                                       const double *lo, const double *hi, int count,
                                       const eli_chart_line_style *style)
{
    if (lo == NULL || hi == NULL)
        return;
    eli_chart__series *s = eli_chart__record(ELI_CHART__BAND, label, count, style);
    if (s == NULL)
        return;
    s->xs = xs;
    s->ys = mean;
    s->lo = lo;
    s->hi = hi;
}

/**
 * Add a series drawn against a reference: y - ref(x) (ELI_CHART_DELTA_DIFF) or
 * y / ref(x) (ELI_CHART_DELTA_RATIO), with ref(x) linearly interpolated over the
 * reference. Outside the reference's x range, and where ref(x) is 0 for a ratio,
 * the series has a gap. Pair it with eli_chart_hline(0) or eli_chart_hline(1).
 *
 * @param label      Legend label.
 * @param xs         x values (NULL = 0..count-1).
 * @param ys         y values.
 * @param count      Number of samples.
 * @param ref_xs     Reference x values, increasing (NULL = 0..ref_count-1).
 * @param ref_ys     Reference y values (non-NULL).
 * @param ref_count  Reference sample count.
 * @param mode       ELI_CHART_DELTA_DIFF or ELI_CHART_DELTA_RATIO.
 * @param style      Look, or NULL.
 *
 * Thread-safe: no  Reentrant: no
 */
static inline void eli_chart_line_delta(const char *label, const double *xs, const double *ys,
                                        int count, const double *ref_xs, const double *ref_ys,
                                        int ref_count, eli_chart_delta_mode mode,
                                        const eli_chart_line_style *style)
{
    if (ys == NULL || ref_ys == NULL)
        return;
    eli_chart__series *s = eli_chart__record(ELI_CHART__DELTA, label, count, style);
    if (s == NULL)
        return;
    s->xs = xs;
    s->ys = ys;
    s->ref_xs = ref_xs;
    s->ref_ys = ref_ys;
    s->ref_count = ref_count;
    s->delta_mode = mode;
}

/** Record one reference line (dropped silently past ELI_CHART_MAX_REFS). */
static inline void eli_chart__record_ref(bool vertical, double value, const char *label)
{
    eli_chart__state *c = &g_eli_chart;
    if (!c->active || c->ref_count >= ELI_CHART_MAX_REFS || !isfinite(value))
        return;
    eli_chart__ref *r = &c->refs[c->ref_count++];
    r->vertical = vertical;
    r->value = value;
    r->label = label;
}

/**
 * A dashed horizontal line at y (a target, zero for deltas), with an optional
 * label at its right end. It counts toward the auto y domain.
 *
 * Thread-safe: no  Reentrant: no
 */
static inline void eli_chart_hline(double y, const char *label)
{
    eli_chart__record_ref(false, y, label);
}

/** A dashed vertical line at x with an optional label at its top. */
static inline void eli_chart_vline(double x, const char *label)
{
    eli_chart__record_ref(true, x, label);
}

/* ---------------------------------------------------------------------------
 * Emitters (called from eli_chart_end with the plot clip pushed)
 * --------------------------------------------------------------------------- */

/** Most points a run keeps before decimation: two per pixel column, plus the ends. */
static inline int eli_chart__decimate_limit(void)
{
    return 2 * (int)g_eli_chart.plot.w + 2;
}

/** Stroke one finite run of screen points in the series' style. */
static inline void eli_chart__stroke_run(eli_draw_list *dl, const eli_vec2 *pts, int n,
                                         const eli_chart__series *s)
{
    if (n == 1) {
        eli_draw_list_add_rect_filled(dl, eli_make_vec2(pts[0].x - 1.5f, pts[0].y - 1.5f),
                                      eli_make_vec2(pts[0].x + 1.5f, pts[0].y + 1.5f),
                                      s->color, 0.0f, ELI_DRAW_ROUND_CORNERS_NONE);
    } else if (s->flags & ELI_CHART_SERIES_DASHED) {
        eli_draw_list_path_clear(dl);
        for (int i = 0; i < n; i++)
            eli_draw_list_path_line_to(dl, pts[i]);
        eli_draw_list_path_stroke_dashed(dl, s->color, ELI_DRAW_NONE, s->thickness, 6.0f, 4.0f);
    } else {
        eli_draw_list_add_polyline(dl, pts, n, s->color, ELI_DRAW_NONE, s->thickness);
    }
    if (s->flags & ELI_CHART_SERIES_MARKERS) {
        for (int i = 0; i < n; i++)
            eli_draw_list_add_rect_filled(dl, eli_make_vec2(pts[i].x - 2.0f, pts[i].y - 2.0f),
                                          eli_make_vec2(pts[i].x + 2.0f, pts[i].y + 2.0f),
                                          s->color, 0.0f, ELI_DRAW_ROUND_CORNERS_NONE);
    }
}

/** Decimate (when long) and stroke a run; returns the points drawn. */
static inline int eli_chart__flush_run(eli_draw_list *dl, eli_vec2 *pts, int n,
                                       const eli_chart__series *s)
{
    if (n <= 0)
        return 0;
    if (n > eli_chart__decimate_limit())
        n = eli_chart_decimate_line(pts, n, g_eli_chart.plot.x);
    eli_chart__stroke_run(dl, pts, n, s);
    return n;
}

/**
 * Draw a series' line (LINE, DELTA, or a BAND's mean), broken at gaps.
 *
 * @return  Points drawn after decimation.
 */
static inline int eli_chart__emit_line(eli_draw_list *dl, const eli_chart__series *s)
{
    eli_vec2 *pts = eli_chart__scratch(s->count);
    if (pts == NULL)
        return 0;
    int run = 0, drawn = 0;
    for (int i = 0; i < s->count; i++) {
        float px = eli_chart__x_px(eli_chart__sample_x(s, i));
        float py = eli_chart__y_px(eli_chart__sample_y(s, i));
        if (!isfinite(px) || !isfinite(py)) {
            drawn += eli_chart__flush_run(dl, pts, run, s);
            run = 0;
            continue;
        }
        pts[run++] = eli_make_vec2(px, py);
    }
    drawn += eli_chart__flush_run(dl, pts, run, s);
    return drawn;
}

/** Fill one run of band steps (pairs of top / bottom points) with quads. */
static inline void eli_chart__fill_band_run(eli_draw_list *dl, eli_vec2 *pts, int steps,
                                            eli_col32 fill)
{
    if (steps > eli_chart__decimate_limit())
        steps = eli_chart_decimate_band(pts, steps, g_eli_chart.plot.x);
    for (int k = 0; k + 1 < steps; k++)
        eli_draw_list_add_quad_filled(dl, pts[2 * k], pts[2 * k + 2], pts[2 * k + 3],
                                      pts[2 * k + 1], fill);
}

/** Draw a band series: the band, then its mean line. Returns the mean points drawn. */
static inline int eli_chart__emit_band(eli_draw_list *dl, const eli_chart__series *s)
{
    eli_vec2 *pts = eli_chart__scratch(2 * s->count);
    if (pts == NULL)
        return 0;
    eli_col32 fill = eli_chart_fill_color(s->color);
    int steps = 0;
    for (int i = 0; i < s->count; i++) {
        float px = eli_chart__x_px(eli_chart__sample_x(s, i));
        float top = eli_chart__y_px(s->hi[i]);
        float bottom = eli_chart__y_px(s->lo[i]);
        if (!isfinite(px) || !isfinite(top) || !isfinite(bottom) || !(s->lo[i] <= s->hi[i])) {
            eli_chart__fill_band_run(dl, pts, steps, fill);
            steps = 0;
            continue;
        }
        if (g_eli_chart.y_flags & ELI_CHART_AXIS_INVERT) {
            float t = top;
            top = bottom;
            bottom = t;
        }
        pts[2 * steps] = eli_make_vec2(px, top);
        pts[2 * steps + 1] = eli_make_vec2(px, bottom);
        steps++;
    }
    eli_chart__fill_band_run(dl, pts, steps, fill);
    return (s->ys != NULL || s->getter != NULL) ? eli_chart__emit_line(dl, s) : 0;
}

/** Draw the reference lines and their labels. */
static inline void eli_chart__emit_refs(eli_draw_list *dl)
{
    const eli_chart__state *c = &g_eli_chart;
    eli_col32 col = eli_get_color_u32(ELI_COL_TEXT_DISABLED, 1.0f);
    float x0 = c->plot.x, x1 = c->plot.x + c->plot.w;
    float y0 = c->plot.y, y1 = c->plot.y + c->plot.h;
    for (int i = 0; i < c->ref_count; i++) {
        const eli_chart__ref *r = &c->refs[i];
        float p = r->vertical ? eli_chart__x_px(r->value) : eli_chart__y_px(r->value);
        if (!isfinite(p))
            continue;
        eli_vec2 a = r->vertical ? eli_make_vec2(p, y0) : eli_make_vec2(x0, p);
        eli_vec2 b = r->vertical ? eli_make_vec2(p, y1) : eli_make_vec2(x1, p);
        eli_draw_list_path_clear(dl);
        eli_draw_list_path_line_to(dl, a);
        eli_draw_list_path_line_to(dl, b);
        eli_draw_list_path_stroke_dashed(dl, col, ELI_DRAW_NONE, 1.0f, 4.0f, 3.0f);
        if (r->label == NULL || r->label[0] == '\0')
            continue;
        eli_vec2 ts = eli_calc_text_size(r->label, NULL);
        eli_vec2 at = r->vertical ? eli_make_vec2(p + 3.0f, y0 + 2.0f)
                                  : eli_make_vec2(x1 - ts.x - 3.0f, p - ts.y - 1.0f);
        eli_draw_list_add_text(dl, at, col, r->label, NULL);
    }
}

/** Index of the sample whose x is nearest screen x mouse_x (finite y only), or -1. */
static inline int eli_chart__nearest_index(const eli_chart__series *s, float mouse_x)
{
    int best = -1;
    float best_d = FLT_MAX;
    for (int i = 0; i < s->count; i++) {
        float px = eli_chart__x_px(eli_chart__sample_x(s, i));
        double y = eli_chart__sample_y(s, i);
        if (s->kind == ELI_CHART__BAND && !isfinite(y))
            y = s->lo[i];
        if (!isfinite(px) || !isfinite(eli_chart__y_px(y)))
            continue;
        float d = fabsf(px - mouse_x);
        if (d < best_d) {
            best_d = d;
            best = i;
        }
    }
    return best;
}

#endif /* ELI_CHART_ELI_CHART_LINE_H */
