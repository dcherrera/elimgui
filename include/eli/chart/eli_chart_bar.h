/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_chart_bar.h
 * @brief Bar charts: eli_chart_bars draws one bar per category with optional
 *        error whiskers. Several bar series group side by side; with
 *        ELI_CHART_HORIZONTAL the bars run along x.
 *
 * @status Chart bars and boxes.
 * @issues None
 * @todo None
 */
#ifndef ELI_CHART_ELI_CHART_BAR_H
#define ELI_CHART_ELI_CHART_BAR_H

#include "eli_chart_category.h"
#include "eli_chart_line.h"

/** Width of an error whisker's caps, in pixels (at most half the bar). */
#define ELI_CHART_CAP_WIDTH 6.0f

/**
 * Add a bar series: values[i] is category i's bar. err_lo / err_hi, when both
 * non-NULL, are absolute bounds drawn as a whisker with caps (e.g. the seed
 * min and max); a non-finite bound draws no whisker. Bars start at 0 on a
 * linear value axis (which then always includes 0) and at the bottom on a log
 * one. A non-finite value draws no bar.
 *
 * @param label    Legend label.
 * @param values   One value per category.
 * @param err_lo   Lower bounds, or NULL.
 * @param err_hi   Upper bounds, or NULL.
 * @param count    Number of values (categories past the axis are not drawn).
 * @param style    Look (colour, flags), or NULL.
 *
 * Thread-safe: no  Reentrant: no
 */
static inline void eli_chart_bars(const char *label, const double *values, const double *err_lo,
                                  const double *err_hi, int count,
                                  const eli_chart_line_style *style)
{
    if (values == NULL)
        return;
    eli_chart__series *s = eli_chart__record(ELI_CHART__BARS, label, count, style);
    if (s == NULL)
        return;
    s->ys = values;
    s->lo = (err_lo != NULL && err_hi != NULL) ? err_lo : NULL;
    s->hi = (err_lo != NULL && err_hi != NULL) ? err_hi : NULL;
    s->slot = g_eli_chart.slot_count++;
}

/**
 * Add a bar series with a colour per bar (e.g. by outcome): as eli_chart_bars, but
 * bar i is filled in colors[i]; a colour with alpha 0, or colors NULL, keeps the
 * series colour. The legend swatch and the hover use the series colour.
 *
 * @param label    Legend label.
 * @param values   One value per category.
 * @param err_lo   Lower bounds, or NULL.
 * @param err_hi   Upper bounds, or NULL.
 * @param colors   One colour per value, or NULL.
 * @param count    Number of values.
 * @param style    Look (colour, flags), or NULL.
 *
 * Thread-safe: no  Reentrant: no
 */
static inline void eli_chart_bars_colored(const char *label, const double *values,
                                          const double *err_lo, const double *err_hi,
                                          const eli_col32 *colors, int count,
                                          const eli_chart_line_style *style)
{
    int before = g_eli_chart.series_count;
    eli_chart_bars(label, values, err_lo, err_hi, count, style);
    if (g_eli_chart.series_count > before)   /* recorded (not dropped) */
        g_eli_chart.series[g_eli_chart.series_count - 1].bar_colors = colors;
}

/** A filled rect between two category / value positions (any order). */
static inline void eli_chart__fill_span(eli_draw_list *dl, float cat0, float cat1, float val0,
                                        float val1, eli_col32 col)
{
    eli_vec2 a = eli_chart__at(cat0, val0), b = eli_chart__at(cat1, val1);
    eli_draw_list_add_rect_filled(dl, eli_make_vec2(fminf(a.x, b.x), fminf(a.y, b.y)),
                                  eli_make_vec2(fmaxf(a.x, b.x), fmaxf(a.y, b.y)), col, 0.0f,
                                  ELI_DRAW_ROUND_CORNERS_NONE);
}

/** A whisker from val0 to val1 at cat, with caps of half width `cap` at both ends. */
static inline void eli_chart__whisker(eli_draw_list *dl, float cat, float val0, float val1,
                                      float cap, eli_col32 col)
{
    eli_draw_list_add_line(dl, eli_chart__at(cat, val0), eli_chart__at(cat, val1), col, 1.0f);
    eli_draw_list_add_line(dl, eli_chart__at(cat - cap, val0), eli_chart__at(cat + cap, val0),
                           col, 1.0f);
    eli_draw_list_add_line(dl, eli_chart__at(cat - cap, val1), eli_chart__at(cat + cap, val1),
                           col, 1.0f);
}

/**
 * Draw a bar series. Returns the bars drawn.
 */
static inline int eli_chart__emit_bars(eli_draw_list *dl, const eli_chart__series *s)
{
    int n = s->count < eli_chart__category_count() ? s->count : eli_chart__category_count();
    float half = eli_max_f(eli_chart__slot_width() * 0.5f - 0.5f, 0.5f);
    float cap = eli_min_f(ELI_CHART_CAP_WIDTH * 0.5f, half * 0.5f);
    float base = eli_chart__bar_base_px();
    eli_col32 whisker = eli_get_color_u32(ELI_COL_TEXT, 0.85f);
    int drawn = 0;
    for (int i = 0; i < n; i++) {
        float top = eli_chart__val_px(s->ys[i]);
        if (!isfinite(top))
            continue;
        float center = eli_chart__slot_center(i, s->slot);
        eli_col32 fill = s->color;
        if (s->bar_colors != NULL && (s->bar_colors[i] & ELI_COL32_A_MASK) != 0)
            fill = s->bar_colors[i];
        eli_chart__fill_span(dl, center - half, center + half, base, top, fill);
        drawn++;
        if (s->lo == NULL)
            continue;
        float lo = eli_chart__val_px(s->lo[i]), hi = eli_chart__val_px(s->hi[i]);
        if (isfinite(lo) && isfinite(hi))
            eli_chart__whisker(dl, center, lo, hi, cap, whisker);
    }
    return drawn;
}

/** Fill a hover item for a bar series at category `cat`; false when it has no bar there. */
static inline bool eli_chart__hover_bars(const eli_chart__series *s, int cat,
                                         eli_chart_hover_item *it)
{
    if (cat >= s->count || !isfinite(s->ys[cat]))
        return false;
    it->index = cat;
    it->x = (double)cat;
    it->y = s->ys[cat];
    it->has_band = s->lo != NULL;
    it->lo = s->lo ? s->lo[cat] : NAN;
    it->hi = s->hi ? s->hi[cat] : NAN;
    return true;
}

#endif /* ELI_CHART_ELI_CHART_BAR_H */
