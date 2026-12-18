/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_diagram_gantt_draw.h
 * @brief Draw a gantt chart: one row per task, sections as banded row groups
 *        labelled on the left, a date axis (day, week or month ticks chosen by
 *        the span), bars in the section colour (crit in the alert colour, done
 *        dimmed, active outlined), milestones as diamonds, and the task name
 *        inside its bar or beside it. Fills the given width.
 *
 * @status Diagram timeline and gantt.
 * @issues None
 * @todo None
 */
#ifndef ELI_DIAGRAM_ELI_DIAGRAM_GANTT_DRAW_H
#define ELI_DIAGRAM_ELI_DIAGRAM_GANTT_DRAW_H

#include "eli_diagram_gantt_parse.h"

#include "../widgets/eli_text_widgets.h"
#include "../widgets/eli_tooltip.h"

/** Fewest pixels between two date ticks. */
#define ELI_DIAGRAM_GANTT_TICK_PX 70.0f

/** Row and column geometry of a gantt chart drawn at a width. */
typedef struct eli_diagram__gantt_geom {
    float x0, y0;            /* top-left of the whole chart          */
    float plot_x, plot_w;    /* the date area                         */
    float rows_y, row_h;     /* first task row and row height         */
    float axis_y;            /* top of the date labels                */
    float height;
} eli_diagram__gantt_geom;

/** Lay a gantt chart out at `origin` with `width`. */
static inline eli_diagram__gantt_geom eli_diagram__gantt_layout(const char *src,
                                                               const eli_diagram__gantt *g,
                                                               eli_vec2 origin, float width)
{
    eli_diagram__gantt_geom m;
    float lh = eli_get_text_line_height(), pad = eli_get_font_size() * 0.5f;
    float left = 0.0f;
    for (int s = 0; s < g->sections.count; s++) {
        const eli_diagram__span *n = &ELI_DIAGRAM__AT(g->sections, eli_diagram__span, s);
        left = eli_max_f(left, eli_calc_text_size(src + n->off, src + n->off + n->len).x);
    }
    m.x0 = origin.x;
    m.y0 = origin.y;
    m.plot_x = origin.x + (left > 0.0f ? left + 2.0f * pad : pad);
    m.plot_w = eli_max_f(width - (m.plot_x - origin.x) - pad, 1.0f);
    m.row_h = floorf(lh + 8.0f);
    m.rows_y = origin.y + (g->title.len > 0 ? lh + pad : 0.0f);
    m.axis_y = m.rows_y + m.row_h * (float)g->tasks.count + 3.0f;
    m.height = m.axis_y + lh + pad - origin.y;
    return m;
}

/** Screen x of a day. */
static inline float eli_diagram__gantt_x(const eli_diagram__gantt *g,
                                         const eli_diagram__gantt_geom *m, int day)
{
    double t = (double)(day - g->first_day) / (double)(g->last_day - g->first_day);
    return m->plot_x + (float)(t * (double)m->plot_w);
}

/**
 * Date ticks: every 1, 2, 7 or 14 days when that leaves ELI_DIAGRAM_GANTT_TICK_PX
 * between labels, else the first of every 1, 2, 3, 6 or 12 months.
 */
static inline void eli_diagram__gantt_axis(eli_draw_list *dl, const eli_diagram__gantt *g,
                                           const eli_diagram__gantt_geom *m)
{
    static const int day_steps[4] = { 1, 2, 7, 14 }, month_steps[5] = { 1, 2, 3, 6, 12 };
    double px_per_day = (double)m->plot_w / (double)(g->last_day - g->first_day);
    eli_col32 grid = eli_get_color_u32(ELI_COL_CHART_GRID, 1.0f);
    eli_col32 text = eli_get_color_u32(ELI_COL_TEXT_DISABLED, 1.0f);
    char buf[16];
    int step = 0;
    for (int k = 0; k < 4 && step == 0; k++)
        if (px_per_day * day_steps[k] >= ELI_DIAGRAM_GANTT_TICK_PX)
            step = day_steps[k];
    int months = 12;
    for (int k = 0; k < 5 && step == 0; k++)
        if (px_per_day * 30.44 * month_steps[k] >= ELI_DIAGRAM_GANTT_TICK_PX) {
            months = month_steps[k];
            break;
        }
    int y, mo, d;
    eli_diagram_date_from_days(g->first_day, &y, &mo, &d);
    for (int day = g->first_day, n = 0; day <= g->last_day && n < 400; n++) {
        if (step == 0) {
            int idx = y * 12 + (mo - 1) + (d > 1 ? 1 : 0) + n * months;
            day = eli_diagram_date_to_days(idx / 12, idx % 12 + 1, 1);
            if (day > g->last_day)
                break;
        }
        float x = floorf(eli_diagram__gantt_x(g, m, day)) + 0.5f;
        eli_draw_list_add_line(dl, eli_make_vec2(x, m->rows_y), eli_make_vec2(x, m->axis_y), grid,
                               1.0f);
        int ty, tm, td;
        eli_diagram_date_from_days(day, &ty, &tm, &td);
        if (step > 0)
            snprintf(buf, sizeof(buf), "%02d-%02d", tm, td);
        else
            snprintf(buf, sizeof(buf), "%04d-%02d", ty, tm);
        float w = eli_calc_text_size(buf, NULL).x;
        float tx = eli_clamp_f(x - w * 0.5f, m->x0, m->plot_x + m->plot_w - w);
        eli_draw_list_add_text(dl, eli_make_vec2(floorf(tx), m->axis_y), text, buf, NULL);
        if (step > 0)
            day += step;
    }
}

/** Section bands and their labels on the left. */
static inline void eli_diagram__gantt_sections(eli_draw_list *dl, const char *src,
                                               const eli_diagram__gantt *g,
                                               const eli_diagram__gantt_geom *m)
{
    eli_col32 text = eli_get_color_u32(ELI_COL_TEXT, 1.0f);
    for (int i = 0; i < g->tasks.count;) {
        int s = ELI_DIAGRAM__AT(g->tasks, eli_diagram__task, i).section, j = i;
        while (j < g->tasks.count && ELI_DIAGRAM__AT(g->tasks, eli_diagram__task, j).section == s)
            j++;
        float y0 = m->rows_y + m->row_h * (float)i, y1 = m->rows_y + m->row_h * (float)j;
        if (s >= 0) {
            eli_col32 band = eli_chart_fill_color(eli_chart_series_color(s));
            uint32_t half = ((band >> ELI_COL32_A_SHIFT) / 2) << ELI_COL32_A_SHIFT;
            band = (band & ~ELI_COL32_A_MASK) | half;
            eli_draw_list_add_rect_filled(dl, eli_make_vec2(m->x0, y0),
                                          eli_make_vec2(m->plot_x + m->plot_w, y1), band, 0.0f,
                                          ELI_DRAW_ROUND_CORNERS_NONE);
            const eli_diagram__span *n = &ELI_DIAGRAM__AT(g->sections, eli_diagram__span, s);
            eli_draw_list_add_text(dl, eli_make_vec2(m->x0 + 2.0f, y0 + 4.0f), text, src + n->off,
                                   src + n->off + n->len);
        }
        i = j;
    }
}

/** One task's bar or milestone and its name. */
static inline void eli_diagram__gantt_task(eli_draw_list *dl, const char *src,
                                           const eli_diagram__gantt *g,
                                           const eli_diagram__gantt_geom *m, int i)
{
    const eli_diagram__task *t = &ELI_DIAGRAM__AT(g->tasks, eli_diagram__task, i);
    float y0 = m->rows_y + m->row_h * (float)i + 3.0f, y1 = y0 + m->row_h - 6.0f;
    float x0 = floorf(eli_diagram__gantt_x(g, m, t->start));
    float x1 = eli_max_f(floorf(eli_diagram__gantt_x(g, m, t->end)), x0 + 2.0f);
    eli_col32 col = eli_chart_series_color(t->crit ? 5 : (t->section < 0 ? 0 : t->section));
    if (t->done) {
        uint32_t dim = (((col >> ELI_COL32_A_SHIFT) * 115) / 255) << ELI_COL32_A_SHIFT;
        col = (col & ~ELI_COL32_A_MASK) | dim;
    }
    float right = x1;
    if (t->milestone) {
        float h = (y1 - y0) * 0.5f, cy = (y0 + y1) * 0.5f;
        eli_draw_list_add_quad_filled(dl, eli_make_vec2(x0, cy - h), eli_make_vec2(x0 + h, cy),
                                      eli_make_vec2(x0, cy + h), eli_make_vec2(x0 - h, cy), col);
        right = x0 + h;
    } else {
        eli_draw_list_add_rect_filled(dl, eli_make_vec2(x0, y0), eli_make_vec2(x1, y1), col, 2.0f,
                                      ELI_DRAW_ROUND_CORNERS_ALL);
        if (t->active)
            eli_draw_list_add_rect(dl, eli_make_vec2(x0, y0), eli_make_vec2(x1, y1),
                                   eli_get_color_u32(ELI_COL_TEXT, 1.0f), 2.0f,
                                   ELI_DRAW_ROUND_CORNERS_ALL, 1.5f);
    }
    const char *name = src + t->name.off;
    eli_vec2 ts = eli_calc_text_size(name, name + t->name.len);
    float ty = floorf((y0 + y1 - ts.y) * 0.5f);
    if (!t->milestone && ts.x + 8.0f <= x1 - x0) {
        eli_draw_list_add_text(dl, eli_make_vec2(floorf((x0 + x1 - ts.x) * 0.5f), ty),
                               eli_chart_contrast_text(col | ELI_COL32_A_MASK), name,
                               name + t->name.len);
    } else {
        float left = (t->milestone ? x0 - (y1 - y0) * 0.5f : x0) - 4.0f - ts.x;
        float tx = right + 4.0f + ts.x > m->plot_x + m->plot_w ? left : right + 4.0f;
        eli_draw_list_add_text(dl, eli_make_vec2(floorf(tx), ty),
                               eli_get_color_u32(ELI_COL_TEXT, 1.0f), name, name + t->name.len);
    }
}

/**
 * Draw a gantt chart laid out by eli_diagram__gantt_layout.
 *
 * Thread-safe: no  Reentrant: no
 */
static inline void eli_diagram__gantt_draw(eli_draw_list *dl, const char *src,
                                           const eli_diagram__gantt *g,
                                           const eli_diagram__gantt_geom *m)
{
    if (g->title.len > 0)
        eli_draw_list_add_text(dl, eli_make_vec2(m->x0, m->y0),
                               eli_get_color_u32(ELI_COL_TEXT, 1.0f), src + g->title.off,
                               src + g->title.off + g->title.len);
    eli_diagram__gantt_sections(dl, src, g, m);
    eli_diagram__gantt_axis(dl, g, m);
    for (int i = 0; i < g->tasks.count; i++)
        eli_diagram__gantt_task(dl, src, g, m, i);
}

/** The task whose row holds screen y, or -1. */
static inline int eli_diagram__gantt_task_at(const eli_diagram__gantt *g,
                                             const eli_diagram__gantt_geom *m, eli_vec2 p)
{
    if (p.x < m->x0 || p.x > m->plot_x + m->plot_w)
        return -1;
    int row = (int)floorf((p.y - m->rows_y) / m->row_h);
    return (p.y >= m->rows_y && row < g->tasks.count) ? row : -1;
}

/** Tooltip for a task: name, then start -> end and the length in days. */
static inline void eli_diagram__gantt_tooltip(const char *src, const eli_diagram__gantt *g, int i)
{
    const eli_diagram__task *t = &ELI_DIAGRAM__AT(g->tasks, eli_diagram__task, i);
    char a[16], b[16];
    eli_diagram_date_format(t->start, a, sizeof(a));
    eli_diagram_date_format(t->end, b, sizeof(b));
    eli_begin_tooltip();
    eli_text("%.*s", t->name.len, src + t->name.off);
    eli_text("%s -> %s (%d days)", a, b, t->end - t->start);
    eli_end_tooltip();
}

#endif /* ELI_DIAGRAM_ELI_DIAGRAM_GANTT_DRAW_H */
