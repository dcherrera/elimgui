/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_chart_state.h
 * @brief Internal chart state: the series record (a fixed pool, no heap), the
 *        reference lines, the point scratch buffer, the data-to-pixel mapping
 *        and per-sample access (array, getter, delta to a reference).
 *
 * Series calls between eli_chart_begin and eli_chart_end only record a
 * descriptor here; eli_chart_end fits, lays out and draws everything.
 *
 * @status Chart core.
 * @issues None
 * @todo None
 */
#ifndef ELI_CHART_ELI_CHART_STATE_H
#define ELI_CHART_ELI_CHART_STATE_H

#include "eli_chart_scale.h"
#include "eli_chart_types.h"

#include "../core/eli_platform.h"
#include "../id/eli_storage.h"
#include "../util/eli_mem.h"

/** Inner padding of the chart frame, in pixels. */
#define ELI_CHART_PAD 4.0f

/** Reference lines (eli_chart_hline / eli_chart_vline) per chart. */
#define ELI_CHART_MAX_REFS 16

/** What a recorded series draws. */
typedef enum {
    ELI_CHART__LINE  = 0,  /* polyline of (x, y)                    */
    ELI_CHART__BAND  = 1,  /* lo..hi quads, then the y line          */
    ELI_CHART__DELTA = 2,  /* polyline of y vs a reference           */
    ELI_CHART__BARS  = 3,  /* one bar per category, error whiskers   */
    ELI_CHART__BOX   = 4,  /* box (or strip) per category            */
    ELI_CHART__SCATTER = 5, /* a marker per (x, y)                   */
    ELI_CHART__HEATMAP = 6  /* a coloured cell per (row, column)     */
} eli_chart__kind;

/** One recorded series. Every pointer is the caller's, borrowed until end. */
typedef struct eli_chart__series {
    eli_chart__kind kind;
    const char *label;
    const double *xs;                   /* NULL = 0..count-1          */
    const double *ys;                   /* or getter                  */
    const double *lo, *hi;              /* band bounds / bar error bounds */
    const int *group_counts;            /* box: samples per category  */
    const float *sizes;                 /* scatter: marker size per point (px), or NULL */
    const char *const *point_labels;    /* scatter: text per point, or NULL */
    const eli_col32 *bar_colors;        /* bars: a colour per bar (alpha 0 = the series'), or NULL */
    int rows, cols;                     /* heatmap grid (values row-major in ys) */
    const char *const *row_names, *const *col_names;
    int map;                            /* heatmap: eli_chart_colormap */
    double center;                      /* heatmap: diverging map centre */
    int slot;                           /* bars / boxes: position in the group */
    double (*getter)(void *data, int idx);
    void *getter_data;
    const double *ref_xs, *ref_ys;      /* delta reference            */
    int ref_count;
    eli_chart_delta_mode delta_mode;
    int count;
    eli_chart_series_flags flags;
    eli_col32 color;                    /* resolved at record time    */
    float thickness;
    eli_id legend_key;                  /* storage key of the hidden bit */
    bool hidden;
} eli_chart__series;

/** One horizontal or vertical reference line. */
typedef struct eli_chart__ref {
    bool vertical;
    double value;
    const char *label;
} eli_chart__ref;

/** Everything one chart needs between begin and end, plus the readouts after. */
typedef struct eli_chart__state {
    bool active;
    eli_id id;
    eli_chart_flags flags;
    eli_rect frame;
    eli_rect plot;
    bool pressed;                       /* the chart item was clicked this frame */
    bool hovered;
    eli_vec2 mouse;
    const char *x_label, *y_label;
    eli_chart_axis_flags x_flags, y_flags;
    bool x_set, y_set;
    double x_lo, x_hi, y_lo, y_hi;
    eli_chart__series series[ELI_CHART_MAX_SERIES];
    int series_count;
    int dropped;
    int palette_next;
    eli_chart__ref refs[ELI_CHART_MAX_REFS];
    int ref_count;
    const char *const *categories;      /* names, borrowed until end   */
    int category_count;
    int slot_count;                     /* bar + box series sharing a category */
    eli_chart_info info;
    eli_chart_hover hover;
} eli_chart__state;

ELI_GLOBAL(eli_chart__state, g_eli_chart, {0});

/* Point scratch, grown on demand and reused every frame (eli_chart_shutdown frees). */
ELI_GLOBAL(eli_vec2 *, g_eli_chart_pts, NULL);
ELI_GLOBAL(int, g_eli_chart_pts_cap, 0);

/* Value scratch (box statistics sort a copy of each category), same lifetime. */
ELI_GLOBAL(double *, g_eli_chart_vals, NULL);
ELI_GLOBAL(int, g_eli_chart_vals_cap, 0);

/* Legend hidden bits when the app set no state storage (as trees do). */
ELI_GLOBAL(eli_storage, g_eli_chart_fallback_storage, {0});

/**
 * The storage holding legend hidden bits: the context's state storage if the
 * app set one, else the chart fallback (freed by eli_chart_shutdown).
 *
 * Thread-safe: no  Reentrant: yes
 */
static inline eli_storage *eli_chart__storage(void)
{
    eli_storage *st = eli_get_state_storage();
    return st ? st : &g_eli_chart_fallback_storage;
}

/**
 * Release the chart scratch buffer and fallback storage. Called from the
 * context's widget shutdown hook so they go back to the allocator that made them.
 *
 * Thread-safe: no  Reentrant: no
 */
static inline void eli_chart_shutdown(void)
{
    eli_storage_clear(&g_eli_chart_fallback_storage);
    eli_mem_free(g_eli_chart_vals);
    g_eli_chart_vals = NULL;
    g_eli_chart_vals_cap = 0;
    eli_mem_free(g_eli_chart_pts);
    g_eli_chart_pts = NULL;
    g_eli_chart_pts_cap = 0;
    g_eli_chart.active = false;
}

/**
 * Scratch room for at least n points, or NULL when the allocator refuses (the
 * caller then draws nothing for that series).
 *
 * Thread-safe: no  Reentrant: no
 */
static inline eli_vec2 *eli_chart__scratch(int n)
{
    if (n > g_eli_chart_pts_cap) {
        int cap = n + n / 2 + 16;
        eli_vec2 *grown = (eli_vec2 *)eli_mem_realloc(
            g_eli_chart_pts, (size_t)g_eli_chart_pts_cap * sizeof(*grown),
            (size_t)cap * sizeof(*grown));
        if (grown == NULL)
            return NULL;
        g_eli_chart_pts = grown;
        g_eli_chart_pts_cap = cap;
    }
    return g_eli_chart_pts;
}

/** Value scratch for at least n doubles, or NULL when the allocator refuses. */
static inline double *eli_chart__scratch_values(int n)
{
    if (n > g_eli_chart_vals_cap) {
        int cap = n + n / 2 + 16;
        double *grown = (double *)eli_mem_realloc(
            g_eli_chart_vals, (size_t)g_eli_chart_vals_cap * sizeof(*grown),
            (size_t)cap * sizeof(*grown));
        if (grown == NULL)
            return NULL;
        g_eli_chart_vals = grown;
        g_eli_chart_vals_cap = cap;
    }
    return g_eli_chart_vals;
}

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

/* ---------------------------------------------------------------------------
 * Mapping
 * --------------------------------------------------------------------------- */

/** Clamp a unit position so far-off values stay finite floats (the plot clips). */
static inline double eli_chart__clamp_unit(double t)
{
    return t < -16.0 ? -16.0 : (t > 17.0 ? 17.0 : t);
}

/** Screen x of a data x, NaN when it has no position (gap). */
static inline float eli_chart__x_px(double x)
{
    const eli_chart__state *c = &g_eli_chart;
    if (!isfinite(x))
        return NAN;
    double t = eli_chart_scale_to_unit(x, c->info.x_min, c->info.x_max,
                                       (c->x_flags & ELI_CHART_AXIS_LOG) != 0);
    if (t != t)
        return NAN;
    if (c->x_flags & ELI_CHART_AXIS_INVERT)
        t = 1.0 - t;
    return (float)((double)c->plot.x + eli_chart__clamp_unit(t) * (double)c->plot.w);
}

/** Screen y of a data y, NaN when it has no position (gap). */
static inline float eli_chart__y_px(double y)
{
    const eli_chart__state *c = &g_eli_chart;
    if (!isfinite(y))
        return NAN;
    double t = eli_chart_scale_to_unit(y, c->info.y_min, c->info.y_max,
                                       (c->y_flags & ELI_CHART_AXIS_LOG) != 0);
    if (t != t)
        return NAN;
    if (c->y_flags & ELI_CHART_AXIS_INVERT)
        t = 1.0 - t;
    return (float)((double)(c->plot.y + c->plot.h) - eli_chart__clamp_unit(t) * (double)c->plot.h);
}

/* ---------------------------------------------------------------------------
 * Sample access
 * --------------------------------------------------------------------------- */

/** x of sample i: xs[i], or i when the series has no xs. */
static inline double eli_chart__sample_x(const eli_chart__series *s, int i)
{
    return s->xs ? s->xs[i] : (double)i;
}

/**
 * The reference's y at x, linearly interpolated over increasing ref_xs (index
 * when ref_xs is NULL). Outside the reference range: NaN (no extrapolation).
 */
static inline double eli_chart__ref_at(const eli_chart__series *s, double x)
{
    int n = s->ref_count;
    if (n <= 0 || !isfinite(x))
        return NAN;
    const double *rx = s->ref_xs;
    double first = rx ? rx[0] : 0.0, last = rx ? rx[n - 1] : (double)(n - 1);
    if (x < first || x > last)
        return NAN;
    int lo = 0, hi = n - 1;
    while (hi - lo > 1) {
        int mid = lo + (hi - lo) / 2;
        double mx = rx ? rx[mid] : (double)mid;
        if (mx <= x) lo = mid; else hi = mid;
    }
    double x0 = rx ? rx[lo] : (double)lo, x1 = rx ? rx[hi] : (double)hi;
    if (x1 == x0)
        return s->ref_ys[lo];
    double t = (x - x0) / (x1 - x0);
    return s->ref_ys[lo] + (s->ref_ys[hi] - s->ref_ys[lo]) * t;
}

/**
 * y of sample i: getter or array (NaN for a band recorded without a mean); for a
 * delta series, compared with its reference.
 */
static inline double eli_chart__sample_y(const eli_chart__series *s, int i)
{
    double y = s->getter ? s->getter(s->getter_data, i) : (s->ys ? s->ys[i] : NAN);
    if (s->kind != ELI_CHART__DELTA)
        return y;
    double r = eli_chart__ref_at(s, eli_chart__sample_x(s, i));
    if (s->delta_mode == ELI_CHART_DELTA_RATIO)
        return (r == 0.0) ? NAN : y / r;
    return y - r;
}

#endif /* ELI_CHART_ELI_CHART_STATE_H */
