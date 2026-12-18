/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_chart_heatmap.h
 * @brief Heatmaps: eli_chart_heatmap colours a rows x cols grid (row 0 at the
 *        top) from a sequential or diverging map, writes the value in cells
 *        big enough to hold it, marks non-finite cells, and draws a colour bar
 *        right of the plot. Grids too fine for the plot merge into blocks that
 *        show their most extreme value.
 *
 * One heatmap per chart (the first visible one sets the axes); it takes no
 * legend row and no palette slot.
 *
 * @status Chart scatter and heatmap.
 * @issues None
 * @todo None
 */
#ifndef ELI_CHART_ELI_CHART_HEATMAP_H
#define ELI_CHART_ELI_CHART_HEATMAP_H

#include "eli_chart_category.h"
#include "eli_chart_line.h"

/** Most cells (or merged blocks) drawn per heatmap: keeps a 16-bit list in range. */
#define ELI_CHART_HEATMAP_MAX_CELLS 8192

/** Smallest cell that gets its value written in it, in pixels. */
#define ELI_CHART_HEATMAP_TEXT_W 28.0f
#define ELI_CHART_HEATMAP_TEXT_H 14.0f

/** Colour bar width and gap from the plot, in pixels. */
#define ELI_CHART_COLORBAR_W 10.0f

/**
 * Add a heatmap: values[r * cols + c] is the cell at row r (from the top) and
 * column c. Names label the rows (left) and columns (bottom); NULL = indices.
 * With ELI_CHART_MAP_DIVERGING the colours are symmetric around `center`
 * (e.g. 0 for differences, 1 for ratios); `center` is ignored otherwise.
 *
 * @param label      Id of the series (hover readout; not in the legend).
 * @param values     rows * cols values, row-major; non-finite = no value.
 * @param rows       Row count.
 * @param cols       Column count.
 * @param row_names  rows names, or NULL.
 * @param col_names  cols names, or NULL.
 * @param map        ELI_CHART_MAP_SEQUENTIAL or ELI_CHART_MAP_DIVERGING.
 * @param center     Centre of a diverging map.
 *
 * Thread-safe: no  Reentrant: no
 */
static inline void eli_chart_heatmap(const char *label, const double *values, int rows, int cols,
                                     const char *const *row_names, const char *const *col_names,
                                     eli_chart_colormap map, double center)
{
    if (values == NULL || rows <= 0 || cols <= 0)
        return;
    eli_chart_line_style no_legend = { ELI_CHART_SERIES_NO_LEGEND, ELI_COL32_WHITE, 0.0f };
    eli_chart__series *s = eli_chart__record(ELI_CHART__HEATMAP, label, rows * cols, &no_legend);
    if (s == NULL)
        return;
    s->ys = values;
    s->rows = rows;
    s->cols = cols;
    s->row_names = row_names;
    s->col_names = col_names;
    s->map = (int)map;
    s->center = isfinite(center) ? center : 0.0;
}

/** The first visible heatmap of the chart, or NULL. */
static inline const eli_chart__series *eli_chart__heatmap(void)
{
    const eli_chart__state *c = &g_eli_chart;
    for (int k = 0; k < c->series_count; k++)
        if (c->series[k].kind == ELI_CHART__HEATMAP && !c->series[k].hidden)
            return &c->series[k];
    return NULL;
}

/** Colour range of a heatmap: data min..max, or symmetric around the centre. */
static inline void eli_chart__heatmap_range(const eli_chart__series *s, double *lo, double *hi)
{
    eli_chart__extent e = {0};
    for (int i = 0; i < s->count; i++)
        eli_chart__extent_add(&e, s->ys[i], false);
    double mn = e.any ? e.lo : 0.0, mx = e.any ? e.hi : 1.0;
    if (s->map == ELI_CHART_MAP_DIVERGING) {
        double d = fmax(fabs(mn - s->center), fabs(mx - s->center));
        if (!(d > 0.0)) d = 1.0;
        mn = s->center - d;
        mx = s->center + d;
    } else if (!(mx > mn)) {
        mn -= 0.5;
        mx += 0.5;
    }
    *lo = mn;
    *hi = mx;
}

/** Colour of value v in a heatmap's range. */
static inline eli_col32 eli_chart__heatmap_color(const eli_chart__series *s, double v, double lo,
                                                 double hi)
{
    return eli_chart_colormap_sample((eli_chart_colormap)s->map, (float)((v - lo) / (hi - lo)));
}

/** Rows and columns merged per drawn block so blocks are >= 1 px and few enough. */
static inline void eli_chart__heatmap_steps(const eli_chart__series *s, int *step_r, int *step_c)
{
    const eli_chart__state *c = &g_eli_chart;
    int sr = (int)ceilf((float)s->rows / eli_max_f(c->plot.h, 1.0f));
    int sc = (int)ceilf((float)s->cols / eli_max_f(c->plot.w, 1.0f));
    sr = sr < 1 ? 1 : sr;
    sc = sc < 1 ? 1 : sc;
    while (((s->rows + sr - 1) / sr) * ((s->cols + sc - 1) / sc) > ELI_CHART_HEATMAP_MAX_CELLS) {
        if ((s->rows + sr - 1) / sr >= (s->cols + sc - 1) / sc) sr++;
        else sc++;
    }
    *step_r = sr;
    *step_c = sc;
}

/**
 * The block's most extreme finite value (furthest from the centre for a
 * diverging map, the largest for a sequential one), or NaN when it has none.
 */
static inline double eli_chart__heatmap_block(const eli_chart__series *s, int r0, int c0,
                                              int step_r, int step_c)
{
    double best = NAN, best_d = -1.0;
    double ref = s->map == ELI_CHART_MAP_DIVERGING ? s->center : -DBL_MAX;
    for (int r = r0; r < r0 + step_r && r < s->rows; r++) {
        for (int col = c0; col < c0 + step_c && col < s->cols; col++) {
            double v = s->ys[r * s->cols + col];
            double d = s->map == ELI_CHART_MAP_DIVERGING ? fabs(v - ref) : v;
            if (isfinite(v) && d > best_d) {
                best_d = d;
                best = v;
            }
        }
    }
    return best;
}

/** Write v centred in a cell in black or white, whichever reads on `fill`. */
static inline void eli_chart__heatmap_text(eli_draw_list *dl, eli_vec2 a, eli_vec2 b, double v,
                                           eli_col32 fill)
{
    char buf[24];
    snprintf(buf, sizeof(buf), "%.3g", v);
    eli_vec2 ts = eli_calc_text_size(buf, NULL);
    if (ts.x > b.x - a.x - 2.0f)
        return;
    eli_vec2 at = eli_make_vec2(floorf((a.x + b.x - ts.x) * 0.5f),
                                floorf((a.y + b.y - ts.y) * 0.5f));
    eli_draw_list_add_text(dl, at, eli_chart_contrast_text(fill), buf, NULL);
}

/** Draw a heatmap's cells (or blocks). Returns the cells drawn. */
static inline int eli_chart__emit_heatmap(eli_draw_list *dl, const eli_chart__series *s)
{
    double lo, hi;
    eli_chart__heatmap_range(s, &lo, &hi);
    int step_r, step_c;
    eli_chart__heatmap_steps(s, &step_r, &step_c);
    eli_col32 empty = eli_get_color_u32(ELI_COL_FRAME_BG, 1.0f);
    eli_col32 mark = eli_get_color_u32(ELI_COL_TEXT_DISABLED, 1.0f);
    int drawn = 0;
    for (int r = 0; r < s->rows; r += step_r) {
        for (int col = 0; col < s->cols; col += step_c) {
            float x0 = eli_chart__x_px((double)col - 0.5);
            float x1 = eli_chart__x_px((double)(col + step_c) - 0.5);
            float y0 = eli_chart__y_px((double)r - 0.5);
            float y1 = eli_chart__y_px((double)(r + step_r) - 0.5);
            eli_vec2 a = eli_make_vec2(floorf(fminf(x0, x1)), floorf(fminf(y0, y1)));
            eli_vec2 b = eli_make_vec2(floorf(fmaxf(x0, x1)), floorf(fmaxf(y0, y1)));
            double v = eli_chart__heatmap_block(s, r, col, step_r, step_c);
            eli_col32 fill = isfinite(v) ? eli_chart__heatmap_color(s, v, lo, hi) : empty;
            eli_draw_list_add_rect_filled(dl, a, b, fill, 0.0f, ELI_DRAW_ROUND_CORNERS_NONE);
            drawn++;
            if (!isfinite(v)) {
                eli_draw_list_add_line(dl, a, b, mark, 1.0f);
                continue;
            }
            bool roomy = b.x - a.x >= ELI_CHART_HEATMAP_TEXT_W &&
                         b.y - a.y >= ELI_CHART_HEATMAP_TEXT_H;
            if (step_r == 1 && step_c == 1 && roomy)
                eli_chart__heatmap_text(dl, a, b, v, fill);
        }
    }
    return drawn;
}

/** Width the colour bar and its labels take right of the plot (0 without a heatmap). */
static inline float eli_chart__colorbar_width(void)
{
    const eli_chart__series *s = eli_chart__heatmap();
    if (s == NULL)
        return 0.0f;
    double lo, hi;
    eli_chart__heatmap_range(s, &lo, &hi);
    eli_chart_ticks t;
    eli_chart_scale_ticks_linear(lo, hi, 4, &t);
    float w = 0.0f;
    char buf[32];
    for (int i = 0; i < t.count; i++) {
        eli_chart_scale_format_tick(t.value[i], &t, ELI_CHART_AXIS_NONE, buf, sizeof(buf));
        w = eli_max_f(w, eli_calc_text_size(buf, NULL).x);
    }
    return 2.0f * ELI_CHART_PAD + ELI_CHART_COLORBAR_W + 4.0f + w;
}

/** Draw the colour bar (gradient strips, border, tick labels) right of the plot. */
static inline void eli_chart__draw_colorbar(eli_draw_list *dl)
{
    const eli_chart__state *c = &g_eli_chart;
    const eli_chart__series *s = eli_chart__heatmap();
    if (s == NULL)
        return;
    double lo, hi;
    eli_chart__heatmap_range(s, &lo, &hi);
    float x0 = c->plot.x + c->plot.w + 2.0f * ELI_CHART_PAD, x1 = x0 + ELI_CHART_COLORBAR_W;
    float top = c->plot.y, h = c->plot.h;
    for (int k = 0; k < ELI_CHART_MAP_STOPS - 1; k++) {
        float t0 = (float)k / (ELI_CHART_MAP_STOPS - 1);
        float t1 = (float)(k + 1) / (ELI_CHART_MAP_STOPS - 1);
        eli_col32 c0 = eli_chart_colormap_sample((eli_chart_colormap)s->map, t0);
        eli_col32 c1 = eli_chart_colormap_sample((eli_chart_colormap)s->map, t1);
        eli_vec2 a = eli_make_vec2(x0, floorf(top + h * (1.0f - t1)));
        eli_vec2 b = eli_make_vec2(x1, floorf(top + h * (1.0f - t0)));
        eli_draw_list_add_rect_filled_multi_color(dl, a, b, c1, c1, c0, c0);
    }
    eli_draw_list_add_rect(dl, eli_make_vec2(x0, top), eli_make_vec2(x1, top + h),
                           eli_get_color_u32(ELI_COL_BORDER, 1.0f), 0.0f,
                           ELI_DRAW_ROUND_CORNERS_NONE, 1.0f);
    eli_chart_ticks t;
    eli_chart_scale_ticks_linear(lo, hi, 4, &t);
    eli_col32 text = eli_get_color_u32(ELI_COL_TEXT_DISABLED, 1.0f);
    char buf[32];
    for (int i = 0; i < t.count; i++) {
        float y = top + h * (float)(1.0 - (t.value[i] - lo) / (hi - lo));
        eli_chart_scale_format_tick(t.value[i], &t, ELI_CHART_AXIS_NONE, buf, sizeof(buf));
        eli_vec2 ts = eli_calc_text_size(buf, NULL);
        eli_draw_list_add_text(dl, eli_make_vec2(x1 + 4.0f, floorf(y - ts.y * 0.5f)), text, buf,
                               NULL);
    }
}

/** Fill a hover item with the cell under the pointer. */
static inline bool eli_chart__hover_heatmap(const eli_chart__series *s, eli_vec2 mouse,
                                            eli_chart_hover_item *it)
{
    const eli_chart__state *c = &g_eli_chart;
    double tx = ((double)mouse.x - c->plot.x) / c->plot.w;
    double ty = ((double)mouse.y - c->plot.y) / c->plot.h;
    int col = (int)floor(c->info.x_min + tx * (c->info.x_max - c->info.x_min) + 0.5);
    int row = (int)floor(c->info.y_min + ty * (c->info.y_max - c->info.y_min) + 0.5);
    if (row < 0 || row >= s->rows || col < 0 || col >= s->cols)
        return false;
    it->index = row * s->cols + col;
    it->x = (double)col;
    it->y = s->ys[it->index];
    it->lo = it->hi = NAN;
    return true;
}

#endif /* ELI_CHART_ELI_CHART_HEATMAP_H */
