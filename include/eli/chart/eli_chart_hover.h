/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_chart_hover.h
 * @brief Chart hover: fill the readout from the pointer (nearest sample for lines,
 *        the category for bars and boxes), draw the hover marks, and the
 *        tooltip window.
 *
 * @status Chart core.
 * @issues None
 * @todo None
 */
#ifndef ELI_CHART_ELI_CHART_HOVER_H
#define ELI_CHART_ELI_CHART_HOVER_H

#include "eli_chart_box.h"
#include "eli_chart_heatmap.h"
#include "eli_chart_line.h"
#include "eli_chart_scatter.h"

#include "../widgets/eli_text_widgets.h"
#include "../widgets/eli_tooltip.h"

/** Fill a hover item for a line-like series: the sample nearest the pointer's x. */
static inline bool eli_chart__hover_line(const eli_chart__series *s, float mouse_x,
                                         eli_chart_hover_item *it)
{
    int i = eli_chart__nearest_index(s, mouse_x);
    if (i < 0)
        return false;
    it->index = i;
    it->x = eli_chart__sample_x(s, i);
    it->y = eli_chart__sample_y(s, i);
    it->has_band = s->kind == ELI_CHART__BAND;
    it->lo = it->has_band ? s->lo[i] : NAN;
    it->hi = it->has_band ? s->hi[i] : NAN;
    return true;
}

/**
 * Fill the hover readout from the pointer (inside the plot, chart item hovered):
 * bars and boxes report the category under the pointer, lines the sample
 * nearest its x.
 */
static inline void eli_chart__update_hover(void)
{
    eli_chart__state *c = &g_eli_chart;
    eli_chart_hover *h = &c->hover;
    h->valid = false;
    h->count = 0;
    h->category = -1;
    h->row = h->col = -1;
    bool inside = c->mouse.x >= c->plot.x && c->mouse.x < c->plot.x + c->plot.w &&
                  c->mouse.y >= c->plot.y && c->mouse.y < c->plot.y + c->plot.h;
    if (!c->hovered || !inside)
        return;
    if (eli_chart__category_count() > 0)
        h->category = eli_chart__category_at(c->mouse);
    for (int k = 0; k < c->series_count; k++) {
        const eli_chart__series *s = &c->series[k];
        if (s->hidden)
            continue;
        eli_chart_hover_item *it = &h->items[h->count];
        memset(it, 0, sizeof(*it));
        it->series = k;
        it->label = s->label;
        bool ok;
        if (s->kind == ELI_CHART__BARS)
            ok = h->category >= 0 && eli_chart__hover_bars(s, h->category, it);
        else if (s->kind == ELI_CHART__BOX)
            ok = h->category >= 0 && eli_chart__hover_box(s, h->category, it);
        else if (s->kind == ELI_CHART__SCATTER)
            ok = eli_chart__hover_scatter(s, c->mouse, it);
        else if (s->kind == ELI_CHART__HEATMAP)
            ok = eli_chart__hover_heatmap(s, c->mouse, it);
        else
            ok = eli_chart__hover_line(s, c->mouse.x, it);
        if (ok)
            h->count++;
    }
    if (h->count > 0) {
        h->valid = true;
        h->x = h->items[0].x;
        const eli_chart__series *first = &c->series[h->items[0].series];
        if (first->kind == ELI_CHART__HEATMAP) {
            h->row = h->items[0].index / first->cols;
            h->col = h->items[0].index % first->cols;
        }
    }
}

/** Shade the hovered category, or draw the crosshair and a mark per line series. */
static inline void eli_chart__draw_hover_marks(eli_draw_list *dl)
{
    const eli_chart__state *c = &g_eli_chart;
    const eli_chart_hover *h = &c->hover;
    if (h->row >= 0) {
        float x0 = eli_chart__x_px((double)h->col - 0.5);
        float x1 = eli_chart__x_px((double)h->col + 0.5);
        float y0 = eli_chart__y_px((double)h->row - 0.5);
        float y1 = eli_chart__y_px((double)h->row + 0.5);
        eli_draw_list_add_rect(dl, eli_make_vec2(fminf(x0, x1), fminf(y0, y1)),
                               eli_make_vec2(fmaxf(x0, x1), fmaxf(y0, y1)),
                               eli_get_color_u32(ELI_COL_TEXT, 1.0f), 0.0f,
                               ELI_DRAW_ROUND_CORNERS_NONE, 2.0f);
        return;
    }
    if (h->category >= 0) {
        float c0 = eli_chart__cat_px((double)h->category - 0.5);
        float c1 = eli_chart__cat_px((double)h->category + 0.5);
        float v0 = eli_chart__horizontal() ? c->plot.x : c->plot.y + c->plot.h;
        float v1 = eli_chart__horizontal() ? c->plot.x + c->plot.w : c->plot.y;
        eli_chart__fill_span(dl, c0, c1, v0, v1, eli_get_color_u32(ELI_COL_TEXT, 0.08f));
        return;
    }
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
}

/** The tooltip: x (or the category), then one coloured line per series. */
static inline void eli_chart__draw_tooltip(void)
{
    const eli_chart__state *c = &g_eli_chart;
    const eli_chart_hover *h = &c->hover;
    char buf[16];
    eli_begin_tooltip();
    if (h->row >= 0) {
        const eli_chart__series *hm = &c->series[h->items[0].series];
        char buf2[16];
        eli_text("%s / %s", eli_chart__axis_name(hm->row_names, hm->rows, h->row, buf, sizeof(buf)),
                 eli_chart__axis_name(hm->col_names, hm->cols, h->col, buf2, sizeof(buf2)));
    } else if (h->category >= 0)
        eli_text("%s", eli_chart__category_label(h->category, buf, sizeof(buf)));
    else
        eli_text("x %.6g", h->x);
    for (int k = 0; k < h->count; k++) {
        const eli_chart_hover_item *it = &h->items[k];
        eli_vec4 col = eli_color_convert_u32_to_float4(c->series[it->series].color);
        int len = (int)(eli_find_rendered_text_end(it->label, NULL) - it->label);
        if (c->series[it->series].kind == ELI_CHART__BOX)
            eli_text_colored(col, "%.*s %.6g [%.6g, %.6g] n=%d", len, it->label, it->y, it->lo,
                             it->hi, it->n);
        else if (it->has_band)
            eli_text_colored(col, "%.*s %.6g [%.6g, %.6g]", len, it->label, it->y, it->lo,
                             it->hi);
        else
            eli_text_colored(col, "%.*s %.6g", len, it->label, it->y);
    }
    eli_end_tooltip();
}

/** Hover marks, then the tooltip window unless ELI_CHART_NO_TOOLTIP. */
static inline void eli_chart__draw_hover(eli_draw_list *dl)
{
    if (!g_eli_chart.hover.valid)
        return;
    eli_chart__draw_hover_marks(dl);
    if (!(g_eli_chart.flags & ELI_CHART_NO_TOOLTIP))
        eli_chart__draw_tooltip();
}

#endif /* ELI_CHART_ELI_CHART_HOVER_H */
