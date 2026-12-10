/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_chart_box.h
 * @brief Box and strip plots: eli_chart_box draws, per category, a box from the
 *        first to the third quartile with the median, whiskers to the most
 *        extreme samples within 1.5 IQR and the outliers as points; with
 *        ELI_CHART_SERIES_STRIP it draws every sample as a point instead,
 *        spread across the slot by a fixed hash so the output is stable.
 *
 * Quartiles interpolate linearly between order statistics (type 7, as R's and
 * NumPy's default) on a sorted copy in the chart's value scratch.
 *
 * @status Chart bars and boxes.
 * @issues None
 * @todo None
 */
#ifndef ELI_CHART_ELI_CHART_BOX_H
#define ELI_CHART_ELI_CHART_BOX_H

#include "eli_chart_bar.h"

/** Summary of one category's samples (finite samples only). */
typedef struct eli_chart_box_stats {
    int n;
    double q1, median, q3;
    double whisker_lo, whisker_hi;    /* most extreme samples within 1.5 IQR */
    double min, max;
} eli_chart_box_stats;

/**
 * Add a box series. samples holds every category's samples back to back:
 * counts[0] for category 0, then counts[1] for category 1, and so on for
 * `groups` categories. Non-finite samples are ignored.
 *
 * @param label    Legend label.
 * @param samples  All samples, category by category.
 * @param counts   Samples per category (groups of them).
 * @param groups   Number of categories.
 * @param style    Look, or NULL. ELI_CHART_SERIES_STRIP draws points.
 *
 * Thread-safe: no  Reentrant: no
 */
static inline void eli_chart_box(const char *label, const double *samples, const int *counts,
                                 int groups, const eli_chart_line_style *style)
{
    if (samples == NULL || counts == NULL)
        return;
    eli_chart__series *s = eli_chart__record(ELI_CHART__BOX, label, groups, style);
    if (s == NULL)
        return;
    s->ys = samples;
    s->group_counts = counts;
    s->slot = g_eli_chart.slot_count++;
}

/** In-place heapsort of n doubles, ascending (deterministic, no allocation). */
static inline void eli_chart__sort(double *v, int n)
{
    for (int start = n / 2 - 1, end = n; end > 1;) {
        int root;
        if (start >= 0) {
            root = start--;
        } else {
            double t = v[0];
            v[0] = v[--end];
            v[end] = t;
            root = 0;
        }
        for (int child; (child = 2 * root + 1) < end; root = child) {
            if (child + 1 < end && v[child + 1] > v[child])
                child++;
            if (!(v[child] > v[root]))
                break;
            double t = v[root];
            v[root] = v[child];
            v[child] = t;
        }
    }
}

/** The p-quantile (type 7) of n sorted values. */
static inline double eli_chart__quantile(const double *v, int n, double p)
{
    double h = (double)(n - 1) * p;
    int lo = (int)floor(h);
    if (lo >= n - 1)
        return v[n - 1];
    return v[lo] + (h - (double)lo) * (v[lo + 1] - v[lo]);
}

/** Offset of category g's first sample. */
static inline int eli_chart__group_offset(const eli_chart__series *s, int g)
{
    int off = 0;
    for (int i = 0; i < g; i++)
        off += s->group_counts[i] > 0 ? s->group_counts[i] : 0;
    return off;
}

/**
 * Sort category g's finite samples into the value scratch and summarise them.
 *
 * @param out_sorted  Receives the sorted samples (scratch; valid until the next call).
 * @return            false when the category has no finite sample or scratch fails.
 */
static inline bool eli_chart__box_stats(const eli_chart__series *s, int g,
                                        eli_chart_box_stats *out, const double **out_sorted)
{
    int count = s->group_counts[g] > 0 ? s->group_counts[g] : 0;
    const double *src = s->ys + eli_chart__group_offset(s, g);
    double *v = eli_chart__scratch_values(count);
    if (v == NULL)
        return false;
    int n = 0;
    for (int i = 0; i < count; i++)
        if (isfinite(src[i]))
            v[n++] = src[i];
    if (n == 0)
        return false;
    eli_chart__sort(v, n);
    out->n = n;
    out->min = v[0];
    out->max = v[n - 1];
    out->q1 = eli_chart__quantile(v, n, 0.25);
    out->median = eli_chart__quantile(v, n, 0.5);
    out->q3 = eli_chart__quantile(v, n, 0.75);
    double reach = 1.5 * (out->q3 - out->q1);
    out->whisker_lo = out->q1;
    out->whisker_hi = out->q3;
    for (int i = 0; i < n; i++) {
        if (v[i] >= out->q1 - reach && v[i] < out->whisker_lo) out->whisker_lo = v[i];
        if (v[i] <= out->q3 + reach && v[i] > out->whisker_hi) out->whisker_hi = v[i];
    }
    *out_sorted = v;
    return true;
}

/** A 3 px square point at a category / value position. */
static inline void eli_chart__point(eli_draw_list *dl, float cat, float val, eli_col32 col)
{
    eli_vec2 p = eli_chart__at(cat, val);
    eli_draw_list_add_rect_filled(dl, eli_make_vec2(p.x - 1.5f, p.y - 1.5f),
                                  eli_make_vec2(p.x + 1.5f, p.y + 1.5f), col, 0.0f,
                                  ELI_DRAW_ROUND_CORNERS_NONE);
}

/** Stable spread in [-0.5, 0.5) for sample i of series k (an integer hash). */
static inline float eli_chart__jitter(int k, int i)
{
    uint32_t h = 2166136261u ^ (uint32_t)k;
    h = (h ^ (uint32_t)i) * 16777619u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return (float)(h & 0xFFFFu) / 65536.0f - 0.5f;
}

/** Draw one category's box, median, whiskers and outliers. */
static inline void eli_chart__draw_box(eli_draw_list *dl, const eli_chart__series *s,
                                       const eli_chart_box_stats *st, const double *sorted,
                                       float center, float half)
{
    float q1 = eli_chart__val_px(st->q1), q3 = eli_chart__val_px(st->q3);
    float med = eli_chart__val_px(st->median);
    if (!isfinite(q1) || !isfinite(q3) || !isfinite(med))
        return;
    eli_chart__fill_span(dl, center - half, center + half, q1, q3, eli_chart_fill_color(s->color));
    eli_vec2 a = eli_chart__at(center - half, q1), b = eli_chart__at(center + half, q3);
    eli_draw_list_add_rect(dl, eli_make_vec2(fminf(a.x, b.x), fminf(a.y, b.y)),
                           eli_make_vec2(fmaxf(a.x, b.x), fmaxf(a.y, b.y)), s->color, 0.0f,
                           ELI_DRAW_ROUND_CORNERS_NONE, 1.0f);
    eli_draw_list_add_line(dl, eli_chart__at(center - half, med), eli_chart__at(center + half, med),
                           s->color, 2.0f);
    float cap = half * 0.5f;
    float wlo = eli_chart__val_px(st->whisker_lo), whi = eli_chart__val_px(st->whisker_hi);
    if (isfinite(wlo))
        eli_chart__whisker(dl, center, q1, wlo, cap, s->color);
    if (isfinite(whi))
        eli_chart__whisker(dl, center, q3, whi, cap, s->color);
    for (int i = 0; i < st->n; i++) {
        if (sorted[i] >= st->whisker_lo && sorted[i] <= st->whisker_hi)
            continue;
        float p = eli_chart__val_px(sorted[i]);
        if (isfinite(p))
            eli_chart__point(dl, center, p, s->color);
    }
}

/** Draw a box series (or its strip). Returns the categories drawn. */
static inline int eli_chart__emit_box(eli_draw_list *dl, const eli_chart__series *s, int k)
{
    int n = s->count < eli_chart__category_count() ? s->count : eli_chart__category_count();
    float half = eli_max_f(eli_chart__slot_width() * 0.5f - 0.5f, 0.5f);
    bool strip = (s->flags & ELI_CHART_SERIES_STRIP) != 0;
    int drawn = 0;
    for (int g = 0; g < n; g++) {
        float center = eli_chart__slot_center(g, s->slot);
        if (strip) {
            const double *src = s->ys + eli_chart__group_offset(s, g);
            for (int i = 0; i < s->group_counts[g]; i++) {
                float p = eli_chart__val_px(src[i]);
                if (isfinite(p))
                    eli_chart__point(dl, center + eli_chart__jitter(k, i) * half * 1.2f, p,
                                     s->color);
            }
            drawn++;
            continue;
        }
        eli_chart_box_stats st;
        const double *sorted = NULL;
        if (!eli_chart__box_stats(s, g, &st, &sorted))
            continue;
        eli_chart__draw_box(dl, s, &st, sorted, center, half);
        drawn++;
    }
    return drawn;
}

/** Fill a hover item for a box series at category `cat`: median, quartiles, n. */
static inline bool eli_chart__hover_box(const eli_chart__series *s, int cat,
                                        eli_chart_hover_item *it)
{
    eli_chart_box_stats st;
    const double *sorted = NULL;
    if (cat >= s->count || !eli_chart__box_stats(s, cat, &st, &sorted))
        return false;
    it->index = cat;
    it->x = (double)cat;
    it->y = st.median;
    it->lo = st.q1;
    it->hi = st.q3;
    it->has_band = true;
    it->n = st.n;
    return true;
}

/** Widen the value extent by a bar or box series (bars also reach 0 when linear). */
static inline void eli_chart__measure_category_series(const eli_chart__series *s,
                                                      eli_chart__extent *e, bool log_axis)
{
    int n = s->count;
    if (s->kind == ELI_CHART__BOX)
        n = eli_chart__group_offset(s, s->count);
    for (int i = 0; i < n; i++) {
        eli_chart__extent_add(e, s->ys[i], log_axis);
        if (s->kind == ELI_CHART__BARS && s->lo != NULL) {
            eli_chart__extent_add(e, s->lo[i], log_axis);
            eli_chart__extent_add(e, s->hi[i], log_axis);
        }
    }
    if (s->kind == ELI_CHART__BARS && !log_axis)
        eli_chart__extent_add(e, 0.0, false);
}

#endif /* ELI_CHART_ELI_CHART_BOX_H */
