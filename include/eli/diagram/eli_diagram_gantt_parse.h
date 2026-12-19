/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_diagram_gantt_parse.h
 * @brief The mermaid `gantt` subset: title, `dateFormat YYYY-MM-DD`, sections,
 *        and tasks `name : [tags,] [id,] [start,] end` with tags done / active
 *        / crit / milestone, start a date or `after id [id...]` (default: the
 *        previous task's end), end a date or a duration (`3d`, `2w`). Starts
 *        that wait on later tasks resolve in passes; unknown ids and cycles are
 *        errors.
 *
 * @status Diagram timeline and gantt.
 * @issues None
 * @todo None
 */
#ifndef ELI_DIAGRAM_ELI_DIAGRAM_GANTT_PARSE_H
#define ELI_DIAGRAM_ELI_DIAGRAM_GANTT_PARSE_H

#include "eli_diagram_date.h"
#include "eli_diagram_timeline.h"

/** Tasks per chart. */
#define ELI_DIAGRAM_GANTT_MAX_TASKS 128

/** How a task's start is given. */
typedef enum {
    ELI_DIAGRAM__START_DATE = 0,
    ELI_DIAGRAM__START_AFTER,     /* after the listed ids (latest end)  */
    ELI_DIAGRAM__START_PREVIOUS   /* the previous task's end            */
} eli_diagram__start_kind;

/** One task. Days are day numbers; end is exclusive (a 3d task spans 3 days). */
typedef struct eli_diagram__task {
    eli_diagram__span name, id, after;
    int section;
    int start_kind;
    int start, end;
    int duration;                 /* days, or -1 when the end is a date */
    bool done, active, crit, milestone;
    bool resolved;
    int line, line_start;         /* where the task was written, for errors */
} eli_diagram__task;

/** A parsed gantt chart. */
typedef struct eli_diagram__gantt {
    eli_diagram__span title;
    eli_diagram__vec sections;    /* eli_diagram__span */
    eli_diagram__vec tasks;       /* eli_diagram__task */
    int first_day, last_day;      /* chart span (last exclusive) */
} eli_diagram__gantt;

/** Free a gantt model. */
static inline void eli_diagram__gantt_free(eli_diagram__gantt *g)
{
    eli_diagram__vec_free(&g->sections);
    eli_diagram__vec_free(&g->tasks);
}

/** True when span s of the source equals word. */
static inline bool eli_diagram__span_is(const char *src, eli_diagram__span s, const char *word)
{
    return (int)strlen(word) == s.len && memcmp(src + s.off, word, (size_t)s.len) == 0;
}

/** Parse a duration "Nd" / "Nw" into days; false when s is not one. */
static inline bool eli_diagram__duration(const char *src, eli_diagram__span s, int *days)
{
    if (s.len < 2 || s.len > 6)
        return false;
    int v = 0;
    for (int i = 0; i < s.len - 1; i++) {
        char c = src[s.off + i];
        if (c < '0' || c > '9')
            return false;
        v = v * 10 + (c - '0');
    }
    char unit = src[s.off + s.len - 1];
    if (unit != 'd' && unit != 'w')
        return false;
    *days = unit == 'w' ? v * 7 : v;
    return true;
}

/** Split the task's item list (after ':') into trimmed comma-separated spans. */
static inline int eli_diagram__task_items(eli_diagram__lex *lx, eli_diagram__span *items, int max)
{
    int n = 0;
    while (lx->pos < lx->stmt_end) {
        eli_diagram__skip_spaces(lx);
        int start = lx->pos;
        while (lx->pos < lx->stmt_end && lx->text[lx->pos] != ',')
            lx->pos++;
        int end = lx->pos;
        while (end > start && eli_diagram__is_space(lx->text[end - 1]))
            end--;
        if (n < max) {
            items[n].off = start;
            items[n].len = end - start;
        }
        n++;
        eli_diagram__match(lx, ",");
    }
    return n;
}

/** Fill a task's start from an item: a date or "after ids". False when it is neither. */
static inline bool eli_diagram__task_start(eli_diagram__lex *lx, eli_diagram__task *t,
                                           eli_diagram__span s)
{
    if (eli_diagram_date_parse(lx->text + s.off, s.len, &t->start)) {
        t->start_kind = ELI_DIAGRAM__START_DATE;
        return true;
    }
    if (s.len > 6 && memcmp(lx->text + s.off, "after ", 6) == 0) {
        t->start_kind = ELI_DIAGRAM__START_AFTER;
        t->after.off = s.off + 6;
        t->after.len = s.len - 6;
        return true;
    }
    return false;
}

/** Fill a task's end from an item: a date or a duration. Records an error otherwise. */
static inline bool eli_diagram__task_end(eli_diagram__lex *lx, eli_diagram__task *t,
                                         eli_diagram__span s)
{
    t->duration = -1;
    if (eli_diagram__duration(lx->text, s, &t->duration))
        return true;
    if (eli_diagram_date_parse(lx->text + s.off, s.len, &t->end))
        return true;
    eli_diagram__error(lx, s.off, "expected an end date (YYYY-MM-DD) or a duration (3d, 2w)");
    return false;
}

/** Parse a task's items: tags, then [id,] [start,] end. */
static inline void eli_diagram__task_fields(eli_diagram__lex *lx, eli_diagram__task *t)
{
    eli_diagram__span items[8];
    int n = eli_diagram__task_items(lx, items, 8), k = 0;
    for (; k < n && k < 8; k++) {
        const char *src = lx->text;
        if (eli_diagram__span_is(src, items[k], "done")) t->done = true;
        else if (eli_diagram__span_is(src, items[k], "active")) t->active = true;
        else if (eli_diagram__span_is(src, items[k], "crit")) t->crit = true;
        else if (eli_diagram__span_is(src, items[k], "milestone")) t->milestone = true;
        else break;
    }
    int rest = n - k;
    eli_diagram__span *r = items + k;
    t->start_kind = ELI_DIAGRAM__START_PREVIOUS;
    if (rest < 1 || rest > 3 || n > 8) {
        eli_diagram__error(lx, lx->pos, "expected [tags,] [id,] [start,] end after ':'");
        return;
    }
    if (rest == 3) {
        t->id = r[0];
        if (!eli_diagram__task_start(lx, t, r[1])) {
            eli_diagram__error(lx, r[1].off, "expected a start date or 'after id'");
            return;
        }
    } else if (rest == 2 && !eli_diagram__task_start(lx, t, r[0])) {
        t->id = r[0];
    }
    eli_diagram__task_end(lx, t, r[rest - 1]);
}

/** Parse one gantt statement. */
static inline void eli_diagram__gantt_statement(eli_diagram__lex *lx, eli_diagram__gantt *g)
{
    static const char *const unsupported[] = { "axisFormat", "excludes", "includes", "todayMarker",
                                               "tickInterval", "weekday", "click" };
    if (eli_diagram__at_word(lx, "title")) {
        lx->pos += 5;
        g->title = eli_diagram__rest(lx);
        return;
    }
    if (eli_diagram__at_word(lx, "dateFormat")) {
        lx->pos += 10;
        eli_diagram__span f = eli_diagram__rest(lx);
        if (!eli_diagram__span_is(lx->text, f, "YYYY-MM-DD"))
            eli_diagram__error(lx, f.off, "only dateFormat YYYY-MM-DD is supported");
        return;
    }
    for (size_t k = 0; k < sizeof(unsupported) / sizeof(unsupported[0]); k++)
        if (eli_diagram__at_word(lx, unsupported[k])) {
            eli_diagram__error(lx, lx->pos, "'%s' is not supported", unsupported[k]);
            return;
        }
    if (eli_diagram__at_word(lx, "section")) {
        lx->pos += 7;
        eli_diagram__span *s = (eli_diagram__span *)eli_diagram__vec_push(&g->sections, sizeof(*s));
        if (s != NULL)
            *s = eli_diagram__rest(lx);
        return;
    }
    int start = lx->pos;
    while (lx->pos < lx->stmt_end && lx->text[lx->pos] != ':')
        lx->pos++;
    if (lx->pos >= lx->stmt_end) {
        eli_diagram__error(lx, start, "expected 'name : dates' for a task");
        return;
    }
    if (g->tasks.count >= ELI_DIAGRAM_GANTT_MAX_TASKS) {
        eli_diagram__error(lx, start, "more than %d tasks", ELI_DIAGRAM_GANTT_MAX_TASKS);
        return;
    }
    int end = lx->pos;
    while (end > start && eli_diagram__is_space(lx->text[end - 1]))
        end--;
    lx->pos++;
    eli_diagram__task *t = (eli_diagram__task *)eli_diagram__vec_push(&g->tasks, sizeof(*t));
    if (t == NULL)
        return;
    t->name.off = start;
    t->name.len = end - start;
    t->section = g->sections.count - 1;
    t->line = lx->line;
    t->line_start = lx->line_start;
    eli_diagram__task_fields(lx, t);
}

/** Index of the task with id `id`, or -1. */
static inline int eli_diagram__task_find(const char *src, const eli_diagram__gantt *g,
                                         const char *id, int len)
{
    for (int i = 0; i < g->tasks.count; i++) {
        const eli_diagram__task *t = &ELI_DIAGRAM__AT(g->tasks, eli_diagram__task, i);
        if (t->id.len == len && memcmp(src + t->id.off, id, (size_t)len) == 0)
            return i;
    }
    return -1;
}

/**
 * The start a task can take now, or false when it waits on an unresolved task.
 * Records an error (and returns false with *unknown set) for an unknown id.
 */
static inline bool eli_diagram__task_try_start(eli_diagram__lex *lx, eli_diagram__gantt *g, int i,
                                               int *start, bool *unknown)
{
    eli_diagram__task *t = &ELI_DIAGRAM__AT(g->tasks, eli_diagram__task, i);
    if (t->start_kind == ELI_DIAGRAM__START_DATE) {
        *start = t->start;
        return true;
    }
    if (t->start_kind == ELI_DIAGRAM__START_PREVIOUS) {
        if (i == 0) {
            *unknown = true;
            lx->line = t->line;
            lx->line_start = t->line_start;
            eli_diagram__error(lx, t->name.off, "the first task needs a start date");
            return false;
        }
        const eli_diagram__task *prev = &ELI_DIAGRAM__AT(g->tasks, eli_diagram__task, i - 1);
        *start = prev->end;
        return prev->resolved;
    }
    const char *p = lx->text + t->after.off, *end = p + t->after.len;
    bool first = true;
    while (p < end) {
        while (p < end && *p == ' ') p++;
        const char *w = p;
        while (p < end && *p != ' ') p++;
        if (p == w)
            break;
        int k = eli_diagram__task_find(lx->text, g, w, (int)(p - w));
        if (k < 0) {
            *unknown = true;
            lx->line = t->line;
            lx->line_start = t->line_start;
            eli_diagram__error(lx, (int)(w - lx->text), "no task has the id '%.*s'",
                               (int)(p - w) > 24 ? 24 : (int)(p - w), w);
            return false;
        }
        const eli_diagram__task *dep = &ELI_DIAGRAM__AT(g->tasks, eli_diagram__task, k);
        if (!dep->resolved)
            return false;
        if (first || dep->end > *start)
            *start = dep->end;
        first = false;
    }
    return !first;
}

/** Resolve every task's start and end in passes; then the chart's day span. */
static inline void eli_diagram__gantt_resolve(eli_diagram__lex *lx, eli_diagram__gantt *g)
{
    int n = g->tasks.count;
    for (int pass = 0, progress = 1; progress && pass <= n; pass++) {
        progress = 0;
        for (int i = 0; i < n; i++) {
            eli_diagram__task *t = &ELI_DIAGRAM__AT(g->tasks, eli_diagram__task, i);
            int start = 0;
            bool unknown = false;
            if (t->resolved || !eli_diagram__task_try_start(lx, g, i, &start, &unknown)) {
                if (unknown)
                    return;
                continue;
            }
            t->start = start;
            if (t->duration >= 0)
                t->end = start + t->duration;
            if (t->end < t->start) {
                lx->line = t->line;
                lx->line_start = t->line_start;
                eli_diagram__error(lx, t->name.off, "the task ends before it starts");
                return;
            }
            t->resolved = true;
            progress = 1;
        }
    }
    g->first_day = 0x7FFFFFFF;
    g->last_day = -0x7FFFFFFF;
    for (int i = 0; i < n; i++) {
        eli_diagram__task *t = &ELI_DIAGRAM__AT(g->tasks, eli_diagram__task, i);
        if (!t->resolved) {
            lx->line = t->line;
            lx->line_start = t->line_start;
            eli_diagram__error(lx, t->name.off, "tasks wait on each other in a cycle");
            return;
        }
        if (t->start < g->first_day) g->first_day = t->start;
        if (t->end > g->last_day) g->last_day = t->end;
    }
    if (g->last_day <= g->first_day)
        g->last_day = g->first_day + 1;
}

/**
 * Parse a gantt chart whose header the lexer is on (cursor after "gantt").
 *
 * Thread-safe: no  Reentrant: yes
 */
static inline void eli_diagram__gantt_parse(eli_diagram__lex *lx, eli_diagram__gantt *g)
{
    if (!eli_diagram__at_end(lx))
        eli_diagram__error(lx, lx->pos, "unexpected text after 'gantt'");
    eli_diagram__lex_end_statement(lx);
    while (eli_diagram__lex_next(lx)) {
        eli_diagram__gantt_statement(lx, g);
        eli_diagram__lex_end_statement(lx);
    }
    if (lx->errors->count > 0)
        return;
    if (g->tasks.count == 0) {
        eli_diagram__error(lx, 0, "no tasks");
        return;
    }
    eli_diagram__gantt_resolve(lx, g);
}

#endif /* ELI_DIAGRAM_ELI_DIAGRAM_GANTT_PARSE_H */
