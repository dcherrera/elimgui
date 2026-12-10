/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_chart_category.h
 * @brief Category axes for bars and boxes: eli_chart_set_categories, the
 *        category / value mapping (swapped by ELI_CHART_HORIZONTAL), the slot a
 *        series takes inside a category group, and the category under a point.
 *
 * Category c sits at axis position c, so the category axis spans
 * [-0.5, count - 0.5]. Bar and box series in one chart share each category,
 * side by side, in record order, inside 80% of the category's width.
 *
 * @status Chart bars and boxes.
 * @issues None
 * @todo None
 */
#ifndef ELI_CHART_ELI_CHART_CATEGORY_H
#define ELI_CHART_ELI_CHART_CATEGORY_H

#include "eli_chart_state.h"

#include "../font/eli_font.h"

/** Share of a category's width the bar / box group fills. */
#define ELI_CHART_GROUP_WIDTH 0.8f

/**
 * Name the categories of the bar / box axis (x, or y with ELI_CHART_HORIZONTAL).
 * The array is borrowed until eli_chart_end. Without names, the category count
 * is the longest bar / box series and the labels are 0, 1, 2, ...
 *
 * @param names  Category names (count of them).
 * @param count  Number of categories (capped at ELI_CHART_MAX_CATEGORIES).
 *
 * Thread-safe: no  Reentrant: no
 */
static inline void eli_chart_set_categories(const char *const *names, int count)
{
    eli_chart__state *c = &g_eli_chart;
    if (!c->active || names == NULL || count <= 0)
        return;
    c->categories = names;
    c->category_count = count > ELI_CHART_MAX_CATEGORIES ? ELI_CHART_MAX_CATEGORIES : count;
}

/** True when the chart puts categories on the y axis. */
static inline bool eli_chart__horizontal(void)
{
    return (g_eli_chart.flags & ELI_CHART_HORIZONTAL) != 0;
}

/** True for the kinds drawn per category. */
static inline bool eli_chart__is_category_kind(eli_chart__kind kind)
{
    return kind == ELI_CHART__BARS || kind == ELI_CHART__BOX;
}

/**
 * Categories on the axis: the names set, else the longest bar / box series
 * (0 when the chart has neither).
 */
static inline int eli_chart__category_count(void)
{
    const eli_chart__state *c = &g_eli_chart;
    if (c->category_count > 0)
        return c->category_count;
    int n = 0;
    for (int k = 0; k < c->series_count; k++) {
        if (eli_chart__is_category_kind(c->series[k].kind) && c->series[k].count > n)
            n = c->series[k].count;
    }
    return n > ELI_CHART_MAX_CATEGORIES ? ELI_CHART_MAX_CATEGORIES : n;
}

/** Screen position of category axis position v (x, or y when horizontal). */
static inline float eli_chart__cat_px(double v)
{
    return eli_chart__horizontal() ? eli_chart__y_px(v) : eli_chart__x_px(v);
}

/** Screen position of a value on the value axis (y, or x when horizontal). */
static inline float eli_chart__val_px(double v)
{
    return eli_chart__horizontal() ? eli_chart__x_px(v) : eli_chart__y_px(v);
}

/** A screen point from a category-axis and a value-axis position. */
static inline eli_vec2 eli_chart__at(float cat, float val)
{
    return eli_chart__horizontal() ? eli_make_vec2(val, cat) : eli_make_vec2(cat, val);
}

/** Pixel width of one series' slot inside a category. */
static inline float eli_chart__slot_width(void)
{
    const eli_chart__state *c = &g_eli_chart;
    float cat_w = fabsf(eli_chart__cat_px(1.0) - eli_chart__cat_px(0.0));
    int slots = c->slot_count > 0 ? c->slot_count : 1;
    return cat_w * ELI_CHART_GROUP_WIDTH / (float)slots;
}

/** Screen centre of a series' slot in category `category`. */
static inline float eli_chart__slot_center(int category, int slot)
{
    const eli_chart__state *c = &g_eli_chart;
    int slots = c->slot_count > 0 ? c->slot_count : 1;
    double offset = ((double)slot + 0.5) / (double)slots - 0.5;
    double pos = (double)category + offset * (double)ELI_CHART_GROUP_WIDTH;
    return eli_chart__cat_px(pos);
}

/** Where bars start: 0 on a linear value axis, the domain bottom on a log one. */
static inline float eli_chart__bar_base_px(void)
{
    const eli_chart__state *c = &g_eli_chart;
    bool horizontal = eli_chart__horizontal();
    eli_chart_axis_flags flags = horizontal ? c->x_flags : c->y_flags;
    if (flags & ELI_CHART_AXIS_LOG)
        return eli_chart__val_px(horizontal ? c->info.x_min : c->info.y_min);
    return eli_chart__val_px(0.0);
}

/** The category under a screen point inside the plot, or -1. */
static inline int eli_chart__category_at(eli_vec2 p)
{
    const eli_chart__state *c = &g_eli_chart;
    bool h = eli_chart__horizontal();
    double lo = h ? c->info.y_min : c->info.x_min;
    double hi = h ? c->info.y_max : c->info.x_max;
    bool invert = ((h ? c->y_flags : c->x_flags) & ELI_CHART_AXIS_INVERT) != 0;
    double t = h ? 1.0 - ((double)p.y - c->plot.y) / c->plot.h
                 : ((double)p.x - c->plot.x) / c->plot.w;
    if (invert)
        t = 1.0 - t;
    int cat = (int)floor(lo + t * (hi - lo) + 0.5);
    return (cat >= 0 && cat < eli_chart__category_count()) ? cat : -1;
}

/** Name i of an axis: names[i], or i when there are no names. */
static inline const char *eli_chart__axis_name(const char *const *names, int name_count, int i,
                                               char *buf, size_t size)
{
    if (names != NULL && i < name_count && names[i] != NULL)
        return names[i];
    snprintf(buf, size, "%d", i);
    return buf;
}

/** Label of category i: its name, or its index when no names were set. */
static inline const char *eli_chart__category_label(int i, char *buf, size_t size)
{
    return eli_chart__axis_name(g_eli_chart.categories, g_eli_chart.category_count, i, buf, size);
}

/** Widest of n axis names. */
static inline float eli_chart__names_width(const char *const *names, int n)
{
    float w = 0.0f;
    char buf[16];
    for (int i = 0; i < n; i++)
        w = eli_max_f(w, eli_calc_text_size(eli_chart__axis_name(names, n, i, buf, sizeof(buf)),
                                            NULL).x);
    return w;
}

#endif /* ELI_CHART_ELI_CHART_CATEGORY_H */
