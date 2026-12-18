/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_chart_decimate.h
 * @brief Pixel-column decimation for chart series: a line keeps at most the
 *        min and max point of each pixel column (plus its first and last
 *        point), a band keeps one step per column spanning the column's extent.
 *        Both work in place on screen-space points in x order.
 *
 * @status Chart core.
 * @issues None
 * @todo None
 */
#ifndef ELI_CHART_ELI_CHART_DECIMATE_H
#define ELI_CHART_ELI_CHART_DECIMATE_H

#include "../core/eli_platform.h"
#include "../core/eli_types.h"

/** Pixel column of a screen x relative to the plot's left edge. */
static inline int eli_chart_decimate__column(float x, float x0)
{
    return (int)floorf(x - x0);
}

/**
 * Write the kept points of one column [begin, end) at out[w...], in index order:
 * the run's first point when is_first, the column's min and max y, the run's
 * last point when is_last. Duplicates are written once.
 *
 * @return  New write position.
 */
static inline int eli_chart_decimate__flush(eli_vec2 *pts, int begin, int end, int w,
                                            bool is_first, bool is_last)
{
    int keep[4];
    int kept = 0;
    int i_min = begin, i_max = begin;
    for (int i = begin + 1; i < end; i++) {
        if (pts[i].y < pts[i_min].y) i_min = i;
        if (pts[i].y > pts[i_max].y) i_max = i;
    }
    int lo = i_min < i_max ? i_min : i_max;
    int hi = i_min < i_max ? i_max : i_min;
    if (is_first) keep[kept++] = begin;
    if (kept == 0 || keep[kept - 1] != lo) keep[kept++] = lo;
    if (keep[kept - 1] != hi) keep[kept++] = hi;
    if (is_last && keep[kept - 1] != end - 1) keep[kept++] = end - 1;
    /* Kept indices are increasing and >= begin >= w, so copying forward is safe. */
    for (int k = 0; k < kept; k++)
        pts[w++] = pts[keep[k]];
    return w;
}

/**
 * Reduce a run of line points (x non-decreasing) to at most two points per
 * pixel column, keeping each column's min and max y and the run's first and
 * last point, so the drawn shape is exact at that resolution.
 *
 * @param pts   Points, rewritten in place.
 * @param n     Point count.
 * @param x0    The plot's left edge (column 0).
 * @return      Points kept.
 *
 * Thread-safe: yes  Reentrant: yes
 */
static inline int eli_chart_decimate_line(eli_vec2 *pts, int n, float x0)
{
    if (n <= 2)
        return n;
    int w = 0, begin = 0;
    int col = eli_chart_decimate__column(pts[0].x, x0);
    for (int i = 1; i <= n; i++) {
        int c = (i < n) ? eli_chart_decimate__column(pts[i].x, x0) : col + 1;
        if (c == col)
            continue;
        w = eli_chart_decimate__flush(pts, begin, i, w, begin == 0, i == n);
        begin = i;
        col = c;
    }
    return w;
}

/**
 * Reduce a band run to one step per pixel column. Steps are stored as pairs:
 * pts[2k] = (x, top), pts[2k + 1] = (x, bottom), screen space (top <= bottom).
 * A column keeps its first x, the smallest top and the largest bottom.
 *
 * @param pts    Step pairs, rewritten in place.
 * @param steps  Step count.
 * @param x0     The plot's left edge.
 * @return       Steps kept.
 *
 * Thread-safe: yes  Reentrant: yes
 */
static inline int eli_chart_decimate_band(eli_vec2 *pts, int steps, float x0)
{
    if (steps <= 2)
        return steps;
    int w = 0;
    int col = eli_chart_decimate__column(pts[0].x, x0);
    eli_vec2 top = pts[0], bottom = pts[1];
    for (int i = 1; i <= steps; i++) {
        int c = (i < steps) ? eli_chart_decimate__column(pts[2 * i].x, x0) : col + 1;
        if (c == col) {
            if (pts[2 * i].y < top.y) top.y = pts[2 * i].y;
            if (pts[2 * i + 1].y > bottom.y) bottom.y = pts[2 * i + 1].y;
            continue;
        }
        pts[2 * w] = top;
        pts[2 * w + 1] = bottom;
        w++;
        if (i < steps) {
            top = pts[2 * i];
            bottom = pts[2 * i + 1];
            col = c;
        }
    }
    return w;
}

#endif /* ELI_CHART_ELI_CHART_DECIMATE_H */
