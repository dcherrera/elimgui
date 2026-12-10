/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_chart_scatter.h
 * @brief Scatter plots: eli_chart_scatter (a square marker per point) and
 *        eli_chart_scatter_ex (per-point sizes and text labels). Large clouds
 *        keep one marker per marker-sized cell; labels that would overlap an
 *        earlier label are skipped.
 *
 * @status Chart scatter and heatmap.
 * @issues None
 * @todo None
 */
#ifndef ELI_CHART_ELI_CHART_SCATTER_H
#define ELI_CHART_ELI_CHART_SCATTER_H

#include "eli_chart_line.h"

/** Default marker size and the size range per point, in pixels. */
#define ELI_CHART_MARKER_SIZE     5.0f
#define ELI_CHART_MARKER_SIZE_MIN 2.0f
#define ELI_CHART_MARKER_SIZE_MAX 40.0f

/** Points above which equal-size markers are thinned to one per cell. */
#define ELI_CHART_SCATTER_DEDUPE 1024

/** Labelled points considered per series, and label boxes remembered for overlap. */
#define ELI_CHART_SCATTER_LABELS 64

/** Hover reach of a scatter point, in pixels. */
#define ELI_CHART_SCATTER_HOVER 8.0f

/**
 * Add a scatter series with per-point sizes and labels. Arrays are borrowed
 * until eli_chart_end. Points with a non-finite coordinate are skipped.
 *
 * @param label         Legend label.
 * @param xs            x values (NULL = 0..count-1).
 * @param ys            y values.
 * @param sizes         Marker side per point in px (clamped 2..40), or NULL for 5.
 * @param point_labels  Text right of each point (left at the plot's right edge; first
 *                      64), or NULL.
 * @param count         Number of points.
 * @param style         Look (colour, NO_LEGEND), or NULL.
 *
 * Thread-safe: no  Reentrant: no
 */
static inline void eli_chart_scatter_ex(const char *label, const double *xs, const double *ys,
                                        const float *sizes, const char *const *point_labels,
                                        int count, const eli_chart_line_style *style)
{
    if (ys == NULL)
        return;
    eli_chart__series *s = eli_chart__record(ELI_CHART__SCATTER, label, count, style);
    if (s == NULL)
        return;
    s->xs = xs;
    s->ys = ys;
    s->sizes = sizes;
    s->point_labels = point_labels;
}

/**
 * Add a scatter series: a 5 px square marker per (x, y), for trade-offs such as
 * speed against quality.
 *
 * Thread-safe: no  Reentrant: no
 */
static inline void eli_chart_scatter(const char *label, const double *xs, const double *ys,
                                     int count, const eli_chart_line_style *style)
{
    eli_chart_scatter_ex(label, xs, ys, NULL, NULL, count, style);
}

/** Marker side of point i. */
static inline float eli_chart__marker_size(const eli_chart__series *s, int i)
{
    if (s->sizes == NULL || !isfinite(s->sizes[i]))
        return ELI_CHART_MARKER_SIZE;
    return eli_clamp_f(s->sizes[i], ELI_CHART_MARKER_SIZE_MIN, ELI_CHART_MARKER_SIZE_MAX);
}

/**
 * Claim the marker cell of p in a bitset over the plot (cells of
 * ELI_CHART_MARKER_SIZE px). Returns false when the cell was already taken.
 */
static inline bool eli_chart__claim_cell(uint8_t *bits, int cells_x, int cells_y, eli_vec2 p)
{
    const eli_chart__state *c = &g_eli_chart;
    int cx = (int)((p.x - c->plot.x) / ELI_CHART_MARKER_SIZE);
    int cy = (int)((p.y - c->plot.y) / ELI_CHART_MARKER_SIZE);
    if (cx < 0 || cy < 0 || cx >= cells_x || cy >= cells_y)
        return true;
    int bit = cy * cells_x + cx;
    if (bits[bit >> 3] & (1u << (bit & 7)))
        return false;
    bits[bit >> 3] |= (uint8_t)(1u << (bit & 7));
    return true;
}

/** Draw the labels of the first labelled points, skipping any that overlap. */
static inline void eli_chart__draw_point_labels(eli_draw_list *dl, const eli_chart__series *s)
{
    eli_rect taken[ELI_CHART_SCATTER_LABELS];
    int n_taken = 0;
    eli_col32 col = eli_get_color_u32(ELI_COL_TEXT, 1.0f);
    int n = s->count < ELI_CHART_SCATTER_LABELS ? s->count : ELI_CHART_SCATTER_LABELS;
    for (int i = 0; i < n; i++) {
        const char *text = s->point_labels[i];
        float px = eli_chart__x_px(eli_chart__sample_x(s, i));
        float py = eli_chart__y_px(s->ys[i]);
        if (text == NULL || text[0] == '\0' || !isfinite(px) || !isfinite(py))
            continue;
        eli_vec2 ts = eli_calc_text_size(text, NULL);
        float gap = eli_chart__marker_size(s, i) * 0.5f + 3.0f;
        float lx = px + gap;
        if (lx + ts.x > g_eli_chart.plot.x + g_eli_chart.plot.w)
            lx = px - gap - ts.x;
        eli_rect r = eli_make_rect(floorf(lx), floorf(py - ts.y * 0.5f), ts.x, ts.y);
        bool overlaps = false;
        for (int k = 0; k < n_taken && !overlaps; k++)
            overlaps = r.x < taken[k].x + taken[k].w && taken[k].x < r.x + r.w &&
                       r.y < taken[k].y + taken[k].h && taken[k].y < r.y + r.h;
        if (overlaps)
            continue;
        taken[n_taken++] = r;
        eli_draw_list_add_text(dl, eli_make_vec2(r.x, r.y), col, text, NULL);
    }
}

/**
 * Draw a scatter series. Equal-size clouds above ELI_CHART_SCATTER_DEDUPE
 * points keep the first point of each marker-sized cell. Returns markers drawn.
 */
static inline int eli_chart__emit_scatter(eli_draw_list *dl, const eli_chart__series *s)
{
    const eli_chart__state *c = &g_eli_chart;
    int cells_x = (int)(c->plot.w / ELI_CHART_MARKER_SIZE) + 1;
    int cells_y = (int)(c->plot.h / ELI_CHART_MARKER_SIZE) + 1;
    uint8_t *bits = NULL;
    if (s->count > ELI_CHART_SCATTER_DEDUPE && s->sizes == NULL) {
        int bytes = (cells_x * cells_y + 7) / 8;
        bits = (uint8_t *)eli_chart__scratch((bytes + (int)sizeof(eli_vec2) - 1) /
                                             (int)sizeof(eli_vec2));
        if (bits != NULL)
            memset(bits, 0, (size_t)bytes);
    }
    int drawn = 0;
    for (int i = 0; i < s->count; i++) {
        eli_vec2 p = eli_make_vec2(eli_chart__x_px(eli_chart__sample_x(s, i)),
                                   eli_chart__y_px(s->ys[i]));
        if (!isfinite(p.x) || !isfinite(p.y))
            continue;
        if (bits != NULL && !eli_chart__claim_cell(bits, cells_x, cells_y, p))
            continue;
        float h = eli_chart__marker_size(s, i) * 0.5f;
        eli_draw_list_add_rect_filled(dl, eli_make_vec2(p.x - h, p.y - h),
                                      eli_make_vec2(p.x + h, p.y + h), s->color, 0.0f,
                                      ELI_DRAW_ROUND_CORNERS_NONE);
        drawn++;
    }
    if (s->point_labels != NULL)
        eli_chart__draw_point_labels(dl, s);
    return drawn;
}

/** Fill a hover item with the point nearest the pointer within 8 px. */
static inline bool eli_chart__hover_scatter(const eli_chart__series *s, eli_vec2 mouse,
                                            eli_chart_hover_item *it)
{
    int best = -1;
    float best_d2 = ELI_CHART_SCATTER_HOVER * ELI_CHART_SCATTER_HOVER;
    for (int i = 0; i < s->count; i++) {
        float dx = eli_chart__x_px(eli_chart__sample_x(s, i)) - mouse.x;
        float dy = eli_chart__y_px(s->ys[i]) - mouse.y;
        float d2 = dx * dx + dy * dy;
        if (isfinite(d2) && d2 <= best_d2) {
            best_d2 = d2;
            best = i;
        }
    }
    if (best < 0)
        return false;
    it->index = best;
    it->x = eli_chart__sample_x(s, best);
    it->y = s->ys[best];
    it->lo = it->hi = NAN;
    return true;
}

#endif /* ELI_CHART_ELI_CHART_SCATTER_H */
