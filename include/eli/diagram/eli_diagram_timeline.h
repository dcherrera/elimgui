/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_diagram_timeline.h
 * @brief The mermaid `timeline` subset: title, sections, periods with events
 *        (`period : event : event`, more on lines starting with ':'). Drawn as
 *        evenly spaced period boxes on an axis, events stacked under each,
 *        sections as coloured bands with their label above.
 *
 * @status Diagram timeline and gantt.
 * @issues None
 * @todo None
 */
#ifndef ELI_DIAGRAM_ELI_DIAGRAM_TIMELINE_H
#define ELI_DIAGRAM_ELI_DIAGRAM_TIMELINE_H

#include "eli_diagram_flowchart_draw.h"
#include "eli_diagram_lex.h"

#include "../chart/eli_chart_palette.h"

/** Periods and events per timeline. */
#define ELI_DIAGRAM_TL_MAX_PERIODS 128
#define ELI_DIAGRAM_TL_MAX_EVENTS  512

/** A slice of the source text. */
typedef struct eli_diagram__span {
    int off, len;
} eli_diagram__span;

/** One period: its label and section (-1 = none). */
typedef struct eli_diagram__tl_period {
    eli_diagram__span text;
    int section;
} eli_diagram__tl_period;

/** One event under a period. */
typedef struct eli_diagram__tl_event {
    eli_diagram__span text;
    int period;
} eli_diagram__tl_event;

/** A parsed timeline. */
typedef struct eli_diagram__timeline {
    eli_diagram__span title;
    eli_diagram__vec sections;   /* eli_diagram__span       */
    eli_diagram__vec periods;    /* eli_diagram__tl_period  */
    eli_diagram__vec events;     /* eli_diagram__tl_event   */
} eli_diagram__timeline;

/** Free a timeline model. */
static inline void eli_diagram__timeline_free(eli_diagram__timeline *t)
{
    eli_diagram__vec_free(&t->sections);
    eli_diagram__vec_free(&t->periods);
    eli_diagram__vec_free(&t->events);
}

/** The rest of the statement, trimmed, as a span. */
static inline eli_diagram__span eli_diagram__rest(eli_diagram__lex *lx)
{
    eli_diagram__skip_spaces(lx);
    eli_diagram__span s = { lx->pos, lx->stmt_end - lx->pos };
    lx->pos = lx->stmt_end;
    return s;
}

/** Add the ':'-separated events from the cursor to period p. */
static inline void eli_diagram__tl_events(eli_diagram__lex *lx, eli_diagram__timeline *t, int p)
{
    while (eli_diagram__match(lx, ":")) {
        eli_diagram__skip_spaces(lx);
        int start = lx->pos;
        while (lx->pos < lx->stmt_end && lx->text[lx->pos] != ':')
            lx->pos++;
        int end = lx->pos;
        while (end > start && eli_diagram__is_space(lx->text[end - 1]))
            end--;
        if (end - start > ELI_DIAGRAM_MAX_LABEL) {
            eli_diagram__error(lx, start, "label longer than %d bytes", ELI_DIAGRAM_MAX_LABEL);
            return;
        }
        if (t->events.count >= ELI_DIAGRAM_TL_MAX_EVENTS) {
            eli_diagram__error(lx, start, "more than %d events", ELI_DIAGRAM_TL_MAX_EVENTS);
            return;
        }
        eli_diagram__tl_event *ev = (eli_diagram__tl_event *)eli_diagram__vec_push(&t->events,
                                                                                 sizeof(*ev));
        if (ev == NULL)
            return;
        ev->text.off = start;
        ev->text.len = end - start;
        ev->period = p;
    }
}

/** Parse one timeline statement. */
static inline void eli_diagram__tl_statement(eli_diagram__lex *lx, eli_diagram__timeline *t)
{
    if (eli_diagram__at_word(lx, "title")) {
        lx->pos += 5;
        t->title = eli_diagram__rest(lx);
        return;
    }
    if (eli_diagram__at_word(lx, "section")) {
        lx->pos += 7;
        eli_diagram__span *s = (eli_diagram__span *)eli_diagram__vec_push(&t->sections, sizeof(*s));
        if (s != NULL)
            *s = eli_diagram__rest(lx);
        return;
    }
    if (eli_diagram__peek(lx, 0) == ':') {
        if (t->periods.count == 0) {
            eli_diagram__error(lx, lx->pos, "an event line needs a period above it");
            return;
        }
        eli_diagram__tl_events(lx, t, t->periods.count - 1);
        return;
    }
    if (t->periods.count >= ELI_DIAGRAM_TL_MAX_PERIODS) {
        eli_diagram__error(lx, lx->pos, "more than %d periods", ELI_DIAGRAM_TL_MAX_PERIODS);
        return;
    }
    int start = lx->pos;
    while (lx->pos < lx->stmt_end && lx->text[lx->pos] != ':')
        lx->pos++;
    int end = lx->pos;
    while (end > start && eli_diagram__is_space(lx->text[end - 1]))
        end--;
    eli_diagram__tl_period *p = (eli_diagram__tl_period *)eli_diagram__vec_push(&t->periods,
                                                                              sizeof(*p));
    if (p == NULL)
        return;
    p->text.off = start;
    p->text.len = end - start;
    p->section = t->sections.count - 1;
    eli_diagram__tl_events(lx, t, t->periods.count - 1);
}

/**
 * Parse a timeline whose header the lexer is on (cursor after "timeline").
 *
 * Thread-safe: no  Reentrant: yes
 */
static inline void eli_diagram__timeline_parse(eli_diagram__lex *lx, eli_diagram__timeline *t)
{
    if (!eli_diagram__at_end(lx))
        eli_diagram__error(lx, lx->pos, "unexpected text after 'timeline'");
    eli_diagram__lex_end_statement(lx);
    while (eli_diagram__lex_next(lx)) {
        eli_diagram__tl_statement(lx, t);
        eli_diagram__lex_end_statement(lx);
    }
    if (lx->errors->count == 0 && t->periods.count == 0)
        eli_diagram__error(lx, 0, "no periods");
}

/** Layout metrics of a timeline, in layout pixels at the current font. */
typedef struct eli_diagram__tl_metrics {
    float col_w, gap, box_h, title_h, section_h, top;
    int most_events;
} eli_diagram__tl_metrics;

/** Measure columns and rows. */
static inline eli_diagram__tl_metrics eli_diagram__tl_measure(const char *src,
                                                             const eli_diagram__timeline *t)
{
    eli_diagram__tl_metrics m;
    float fs = eli_get_font_size(), lh = eli_get_text_line_height();
    m.col_w = fs * 6.0f;
    m.gap = fs;
    m.box_h = lh + fs * 0.6f;
    m.title_h = t->title.len > 0 ? lh + fs * 0.5f : 0.0f;
    m.section_h = t->sections.count > 0 ? lh + fs * 0.4f : 0.0f;
    m.most_events = 0;
    for (int i = 0; i < t->periods.count; i++) {
        const eli_diagram__tl_period *p = &ELI_DIAGRAM__AT(t->periods, eli_diagram__tl_period, i);
        const char *pt = src + p->text.off;
        m.col_w = eli_max_f(m.col_w, eli_calc_text_size(pt, pt + p->text.len).x + fs);
        int n = 0;
        for (int k = 0; k < t->events.count; k++) {
            const eli_diagram__tl_event *ev = &ELI_DIAGRAM__AT(t->events, eli_diagram__tl_event, k);
            if (ev->period != i)
                continue;
            n++;
            const char *et = src + ev->text.off;
            m.col_w = eli_max_f(m.col_w, eli_calc_text_size(et, et + ev->text.len).x + fs);
        }
        if (n > m.most_events)
            m.most_events = n;
    }
    m.top = m.title_h + m.section_h;
    return m;
}

/** Natural size of a timeline in layout pixels. */
static inline eli_vec2 eli_diagram__tl_size(const eli_diagram__timeline *t,
                                            const eli_diagram__tl_metrics *m)
{
    int n = t->periods.count;
    float w = (float)n * m->col_w + (float)(n > 0 ? n - 1 : 0) * m->gap;
    float h = m->top + m->box_h + (float)m->most_events * (m->box_h + m->gap * 0.5f) + m->gap;
    return eli_make_vec2(w, h);
}

/** A box with centred text, in layout coordinates. */
static inline void eli_diagram__tl_box(eli_draw_list *dl, const eli_diagram__view *v,
                                       const char *text, int len, float x, float y, float w,
                                       float h, eli_col32 fill, eli_col32 line)
{
    eli_vec2 a = eli_diagram__to_screen(v, eli_make_vec2(x, y));
    eli_vec2 b = eli_diagram__to_screen(v, eli_make_vec2(x + w, y + h));
    eli_draw_list_add_rect_filled(dl, a, b, fill, 3.0f * v->scale, ELI_DRAW_ROUND_CORNERS_ALL);
    eli_draw_list_add_rect(dl, a, b, line, 3.0f * v->scale, ELI_DRAW_ROUND_CORNERS_ALL, 1.0f);
    eli_diagram__text_centered(dl, v, eli_make_vec2((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f), text,
                               len, eli_get_color_u32(ELI_COL_TEXT, 1.0f));
}

/** Draw the section bands and labels behind their periods. */
static inline void eli_diagram__tl_sections(eli_draw_list *dl, const eli_diagram__view *v,
                                            const char *src, const eli_diagram__timeline *t,
                                            const eli_diagram__tl_metrics *m, float height)
{
    for (int s = 0; s < t->sections.count; s++) {
        int first = -1, last = -1;
        for (int i = 0; i < t->periods.count; i++)
            if (ELI_DIAGRAM__AT(t->periods, eli_diagram__tl_period, i).section == s) {
                if (first < 0) first = i;
                last = i;
            }
        if (first < 0)
            continue;
        float x0 = (float)first * (m->col_w + m->gap) - m->gap * 0.4f;
        float x1 = (float)last * (m->col_w + m->gap) + m->col_w + m->gap * 0.4f;
        eli_col32 col = eli_chart_series_color(s);
        eli_draw_list_add_rect_filled(dl, eli_diagram__to_screen(v, eli_make_vec2(x0, m->title_h)),
                                      eli_diagram__to_screen(v, eli_make_vec2(x1, height)),
                                      eli_chart_fill_color(col), 3.0f * v->scale,
                                      ELI_DRAW_ROUND_CORNERS_ALL);
        const eli_diagram__span *name = &ELI_DIAGRAM__AT(t->sections, eli_diagram__span, s);
        eli_vec2 c = eli_diagram__to_screen(v, eli_make_vec2((x0 + x1) * 0.5f,
                                                             m->title_h + m->section_h * 0.5f));
        eli_diagram__text_centered(dl, v, c, src + name->off, name->len,
                                   eli_get_color_u32(ELI_COL_TEXT, 1.0f));
    }
}

/**
 * Draw a timeline at view v (layout pixels scaled by v->scale).
 *
 * Thread-safe: no  Reentrant: no
 */
static inline void eli_diagram__timeline_draw(eli_draw_list *dl, const eli_diagram__view *v,
                                              const char *src, const eli_diagram__timeline *t)
{
    eli_diagram__tl_metrics m = eli_diagram__tl_measure(src, t);
    eli_vec2 size = eli_diagram__tl_size(t, &m);
    eli_col32 text = eli_get_color_u32(ELI_COL_TEXT, 1.0f);
    if (t->title.len > 0)
        eli_draw_list_add_text_ex(dl, v->font, v->font_size, v->origin, text, src + t->title.off,
                                  src + t->title.off + t->title.len, 0.0f, NULL);
    eli_diagram__tl_sections(dl, v, src, t, &m, size.y);
    float axis_y = m.top + m.box_h * 0.5f;
    eli_col32 line = eli_get_color_u32(ELI_COL_BORDER, 1.0f);
    eli_draw_list_add_line(dl, eli_diagram__to_screen(v, eli_make_vec2(0.0f, axis_y)),
                           eli_diagram__to_screen(v, eli_make_vec2(size.x, axis_y)),
                           eli_get_color_u32(ELI_COL_TEXT_DISABLED, 1.0f), 2.0f * v->scale);
    eli_col32 fill = eli_get_color_u32(ELI_COL_FRAME_BG, 1.0f);
    eli_col32 event_fill = eli_get_color_u32(ELI_COL_WINDOW_BG, 1.0f);
    for (int i = 0; i < t->periods.count; i++) {
        const eli_diagram__tl_period *p = &ELI_DIAGRAM__AT(t->periods, eli_diagram__tl_period, i);
        float x = (float)i * (m.col_w + m.gap);
        eli_col32 edge = p->section >= 0 ? eli_chart_series_color(p->section) : line;
        eli_diagram__tl_box(dl, v, src + p->text.off, p->text.len, x, m.top, m.col_w, m.box_h,
                            fill, edge);
        float y = m.top + m.box_h + m.gap * 0.5f;
        for (int k = 0; k < t->events.count; k++) {
            const eli_diagram__tl_event *ev = &ELI_DIAGRAM__AT(t->events, eli_diagram__tl_event, k);
            if (ev->period != i)
                continue;
            eli_diagram__tl_box(dl, v, src + ev->text.off, ev->text.len, x, y, m.col_w, m.box_h,
                                event_fill, line);
            y += m.box_h + m.gap * 0.5f;
        }
    }
}

#endif /* ELI_DIAGRAM_ELI_DIAGRAM_TIMELINE_H */
