/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_diagram_xychart.h
 * @brief The mermaid `xychart-beta` subset: title, x-axis categories or a
 *        numeric range, y-axis label and range, any number of bar and line
 *        series, `horizontal`. Parsed into a small model and drawn through the
 *        chart widgets (eli_chart_bars / eli_chart_line), so it looks exactly
 *        like a hand-written chart. The syntax is below the header.
 *
 * @status Diagram xy chart.
 * @issues None
 * @todo None
 */
#ifndef ELI_DIAGRAM_ELI_DIAGRAM_XYCHART_H
#define ELI_DIAGRAM_ELI_DIAGRAM_XYCHART_H

#include "eli_diagram_lex.h"

#include "../chart/eli_chart.h"

/*
 * xychart-beta [horizontal]
 *   title "text"                         (or title text)
 *   x-axis [a, "b c", d]                 categories
 *   x-axis "label" [a, b]                label + categories
 *   x-axis "label" 0 --> 100             label + numeric range (labels the points)
 *   y-axis "label" [lo --> hi]           label, optional range
 *   bar [1, 2.5, -3, 4e2]                any number of bar / line series
 *   line [ ... ]
 */

/** Values per series and series per chart. */
#define ELI_DIAGRAM_XY_MAX_VALUES 256
#define ELI_DIAGRAM_XY_MAX_SERIES 32

/** One bar or line series: values[first .. first + count) in the model's values. */
typedef struct eli_diagram__xy_series {
    bool line;
    int first, count;
    int at_line;             /* source line, for the length check's error */
} eli_diagram__xy_series;

/** A parsed xy chart. Names are NUL-terminated copies in `names`, pointed to by `name_ptrs`. */
typedef struct eli_diagram__xy {
    bool horizontal;
    int title_off, title_len;
    int x_label_off, x_label_len;
    int y_label_off, y_label_len;
    bool x_range, y_range;
    double x_lo, x_hi, y_lo, y_hi;
    int category_count;
    eli_diagram__vec values;     /* double                                   */
    eli_diagram__vec series;     /* eli_diagram__xy_series                   */
    eli_diagram__vec names;      /* char: categories, then series labels     */
    eli_diagram__vec name_ptrs;  /* const char *: categories, then series    */
    eli_diagram__vec label_text; /* char: NUL-terminated axis labels + title */
    int x_label_at, y_label_at, title_at;   /* offsets in label_text, -1 none */
} eli_diagram__xy;

/** Free an xy model. */
static inline void eli_diagram__xy_free(eli_diagram__xy *xy)
{
    eli_diagram__vec_free(&xy->values);
    eli_diagram__vec_free(&xy->series);
    eli_diagram__vec_free(&xy->names);
    eli_diagram__vec_free(&xy->name_ptrs);
    eli_diagram__vec_free(&xy->label_text);
}

/**
 * Read a decimal number ([-+]digits[.digits][e[-+]digits]) at the cursor. Digits
 * accumulate as an integer and scale by an exact power of ten, so the result
 * is the same on every platform.
 */
static inline bool eli_diagram__read_number(eli_diagram__lex *lx, double *out)
{
    eli_diagram__skip_spaces(lx);
    int start = lx->pos;
    bool neg = eli_diagram__match(lx, "-");
    if (!neg)
        eli_diagram__match(lx, "+");
    double mant = 0.0;
    int digits = 0, exp10 = 0;
    for (char c; (c = eli_diagram__peek(lx, 0)) >= '0' && c <= '9'; lx->pos++, digits++)
        mant = mant * 10.0 + (double)(c - '0');
    if (eli_diagram__match(lx, "."))
        for (char c; (c = eli_diagram__peek(lx, 0)) >= '0' && c <= '9'; lx->pos++, digits++) {
            mant = mant * 10.0 + (double)(c - '0');
            exp10--;
        }
    if (digits == 0) {
        lx->pos = start;
        return false;
    }
    char e = eli_diagram__peek(lx, 0);
    if (e == 'e' || e == 'E') {
        lx->pos++;
        bool eneg = eli_diagram__match(lx, "-");
        if (!eneg)
            eli_diagram__match(lx, "+");
        int ev = 0, ed = 0;
        for (char c; (c = eli_diagram__peek(lx, 0)) >= '0' && c <= '9'; lx->pos++, ed++)
            ev = ev < 400 ? ev * 10 + (c - '0') : ev;
        if (ed == 0) {
            eli_diagram__error(lx, lx->pos, "expected digits after the exponent");
            return false;
        }
        exp10 += eneg ? -ev : ev;
    }
    double scale = eli_chart_scale_pow10(exp10 >= 0 ? exp10 : -exp10);
    double v = exp10 >= 0 ? mant * scale : mant / scale;
    *out = neg ? -v : v;
    return true;
}

/** Append a NUL-terminated copy of text[off, off + len) to a char vec; returns its offset. */
static inline int eli_diagram__copy_string(eli_diagram__vec *chars, const char *text, int off,
                                           int len)
{
    int at = chars->count;
    for (int i = 0; i <= len; i++) {
        char *c = (char *)eli_diagram__vec_push(chars, 1);
        if (c == NULL)
            return -1;
        *c = i < len ? text[off + i] : '\0';
    }
    return at;
}

/** Read an optional "quoted" or bare label (bare: up to `[` or a digit/sign range). */
static inline bool eli_diagram__xy_label(eli_diagram__lex *lx, int *off, int *len)
{
    eli_diagram__skip_spaces(lx);
    *off = lx->pos;
    *len = 0;
    if (eli_diagram__peek(lx, 0) == '"') {
        lx->pos++;
        eli_diagram__read_until(lx, "\"", off, len);
        return !lx->failed;
    }
    int q = lx->pos;
    while (q < lx->stmt_end && lx->text[q] != '[' && !(lx->text[q] >= '0' && lx->text[q] <= '9') &&
           lx->text[q] != '-' && lx->text[q] != '+')
        q++;
    int end = q;
    while (end > lx->pos && eli_diagram__is_space(lx->text[end - 1]))
        end--;
    *len = end - lx->pos;
    lx->pos = q;
    return true;
}

/** Parse "[a, "b c", d]" into category names. */
static inline void eli_diagram__xy_categories(eli_diagram__lex *lx, eli_diagram__xy *xy)
{
    xy->category_count = 0;
    xy->names.count = 0;
    do {
        eli_diagram__skip_spaces(lx);
        int off = lx->pos, len = 0;
        if (eli_diagram__peek(lx, 0) == '"') {
            lx->pos++;
            if (!eli_diagram__read_until(lx, "\"", &off, &len))
                return;
        } else {
            while (lx->pos < lx->stmt_end && lx->text[lx->pos] != ',' && lx->text[lx->pos] != ']')
                lx->pos++;
            len = lx->pos - off;
            while (len > 0 && eli_diagram__is_space(lx->text[off + len - 1]))
                len--;
        }
        if (xy->category_count >= ELI_DIAGRAM_XY_MAX_VALUES) {
            eli_diagram__error(lx, off, "more than %d categories", ELI_DIAGRAM_XY_MAX_VALUES);
            return;
        }
        if (len > ELI_DIAGRAM_MAX_LABEL) {
            eli_diagram__error(lx, off, "label longer than %d bytes", ELI_DIAGRAM_MAX_LABEL);
            return;
        }
        eli_diagram__copy_string(&xy->names, lx->text, off, len);
        xy->category_count++;
        eli_diagram__skip_spaces(lx);
    } while (eli_diagram__match(lx, ","));
    if (!eli_diagram__match(lx, "]"))
        eli_diagram__error(lx, lx->pos, "expected ',' or ']'");
}

/** Parse "lo --> hi" into a range. */
static inline bool eli_diagram__xy_range(eli_diagram__lex *lx, double *lo, double *hi)
{
    if (!eli_diagram__read_number(lx, lo)) {
        if (!lx->failed)
            eli_diagram__error(lx, lx->pos, "expected a number");
        return false;
    }
    eli_diagram__skip_spaces(lx);
    if (!eli_diagram__match(lx, "-->")) {
        eli_diagram__error(lx, lx->pos, "expected '-->' between the range ends");
        return false;
    }
    if (!eli_diagram__read_number(lx, hi)) {
        if (!lx->failed)
            eli_diagram__error(lx, lx->pos, "expected a number");
        return false;
    }
    if (!(*hi > *lo)) {
        eli_diagram__error(lx, lx->pos, "the range must increase");
        return false;
    }
    return true;
}

/** Parse "[n, n, ...]" as a new series. */
static inline void eli_diagram__xy_values(eli_diagram__lex *lx, eli_diagram__xy *xy, bool line)
{
    eli_diagram__skip_spaces(lx);
    if (!eli_diagram__match(lx, "[")) {
        eli_diagram__error(lx, lx->pos, "expected '[' and a list of numbers");
        return;
    }
    if (xy->series.count >= ELI_DIAGRAM_XY_MAX_SERIES) {
        eli_diagram__error(lx, lx->pos, "more than %d series", ELI_DIAGRAM_XY_MAX_SERIES);
        return;
    }
    eli_diagram__xy_series s = { line, xy->values.count, 0, lx->line };
    do {
        double v = 0.0;
        if (!eli_diagram__read_number(lx, &v)) {
            if (!lx->failed)
                eli_diagram__error(lx, lx->pos, "expected a number");
            return;
        }
        if (s.count >= ELI_DIAGRAM_XY_MAX_VALUES) {
            eli_diagram__error(lx, lx->pos, "more than %d values", ELI_DIAGRAM_XY_MAX_VALUES);
            return;
        }
        double *slot = (double *)eli_diagram__vec_push(&xy->values, sizeof(double));
        if (slot == NULL)
            return;
        *slot = v;
        s.count++;
        eli_diagram__skip_spaces(lx);
    } while (eli_diagram__match(lx, ","));
    if (!eli_diagram__match(lx, "]")) {
        eli_diagram__error(lx, lx->pos, "expected ',' or ']'");
        return;
    }
    eli_diagram__xy_series *slot = (eli_diagram__xy_series *)eli_diagram__vec_push(&xy->series,
                                                                                 sizeof(s));
    if (slot != NULL)
        *slot = s;
}

/** Parse an "x-axis" / "y-axis" statement after its keyword. */
static inline void eli_diagram__xy_axis(eli_diagram__lex *lx, eli_diagram__xy *xy, bool x)
{
    int off = 0, len = 0;
    eli_diagram__xy_label(lx, &off, &len);
    if (lx->failed)
        return;
    if (x) {
        xy->x_label_off = off;
        xy->x_label_len = len;
    } else {
        xy->y_label_off = off;
        xy->y_label_len = len;
    }
    if (eli_diagram__at_end(lx))
        return;
    if (eli_diagram__match(lx, "[")) {
        if (x) {
            eli_diagram__xy_categories(lx, xy);
            return;
        }
        if (eli_diagram__xy_range(lx, &xy->y_lo, &xy->y_hi)) {
            xy->y_range = true;
            eli_diagram__skip_spaces(lx);
            if (!eli_diagram__match(lx, "]"))
                eli_diagram__error(lx, lx->pos, "expected ']'");
        }
        return;
    }
    bool *has = x ? &xy->x_range : &xy->y_range;
    *has = eli_diagram__xy_range(lx, x ? &xy->x_lo : &xy->y_lo, x ? &xy->x_hi : &xy->y_hi);
}

/** Parse one statement of the chart body. */
static inline void eli_diagram__xy_statement(eli_diagram__lex *lx, eli_diagram__xy *xy)
{
    if (eli_diagram__at_word(lx, "title")) {
        lx->pos += 5;
        eli_diagram__skip_spaces(lx);
        if (eli_diagram__match(lx, "\"")) {
            eli_diagram__read_until(lx, "\"", &xy->title_off, &xy->title_len);
        } else {
            xy->title_off = lx->pos;
            xy->title_len = lx->stmt_end - lx->pos;
            lx->pos = lx->stmt_end;
        }
    } else if (eli_diagram__match(lx, "x-axis")) {
        eli_diagram__xy_axis(lx, xy, true);
    } else if (eli_diagram__match(lx, "y-axis")) {
        eli_diagram__xy_axis(lx, xy, false);
    } else if (eli_diagram__at_word(lx, "bar") || eli_diagram__at_word(lx, "line")) {
        bool line = eli_diagram__at_word(lx, "line");
        lx->pos += line ? 4 : 3;
        eli_diagram__xy_values(lx, xy, line);
    } else {
        eli_diagram__error(lx, lx->pos, "expected title, x-axis, y-axis, bar or line");
        return;
    }
    if (!lx->failed && !eli_diagram__at_end(lx))
        eli_diagram__error(lx, lx->pos, "unexpected text after the statement");
}

/**
 * Check series lengths against the categories and build the NUL-terminated
 * names the chart widgets take: category names (or the numeric range's point
 * values), then "bar 1", "line 2", ... for the legend, and the axis labels.
 */
static inline void eli_diagram__xy_finish(eli_diagram__lex *lx, eli_diagram__xy *xy)
{
    int n = xy->category_count;
    for (int k = 0; k < xy->series.count; k++) {
        const eli_diagram__xy_series *s = &ELI_DIAGRAM__AT(xy->series, eli_diagram__xy_series, k);
        if (n == 0)
            n = s->count;
        if (s->count != n) {
            lx->line = s->at_line;
            lx->line_start = 0;
            eli_diagram__error(lx, 0, "%d values for %d categories", s->count, n);
        }
        if (s->line && xy->horizontal)
            eli_diagram__error(lx, 0, "line series in a horizontal xychart are not supported");
    }
    if (lx->errors->count > 0)
        return;
    char buf[48];
    if (xy->category_count == 0) {
        for (int i = 0; i < n; i++) {
            double v = (double)(i + 1);
            if (xy->x_range && n > 1)
                v = xy->x_lo + (xy->x_hi - xy->x_lo) * i / (n - 1);
            int len = snprintf(buf, sizeof(buf), "%.4g", v);
            eli_diagram__copy_string(&xy->names, buf, 0, len);
        }
        xy->category_count = n;
    }
    for (int k = 0, bars = 0, lines = 0; k < xy->series.count; k++) {
        bool line = ELI_DIAGRAM__AT(xy->series, eli_diagram__xy_series, k).line;
        int len = snprintf(buf, sizeof(buf), "%s %d", line ? "line" : "bar",
                           line ? ++lines : ++bars);
        eli_diagram__copy_string(&xy->names, buf, 0, len);
    }
    int count = xy->category_count + xy->series.count;
    if (!eli_diagram__vec_resize(&xy->name_ptrs, sizeof(const char *), count))
        return;
    const char *p = (const char *)xy->names.data;
    for (int i = 0; i < count; i++) {
        ELI_DIAGRAM__AT(xy->name_ptrs, const char *, i) = p;
        p += strlen(p) + 1;
    }
    eli_diagram__vec *t = &xy->label_text;
    xy->x_label_at = xy->x_label_len
                         ? eli_diagram__copy_string(t, lx->text, xy->x_label_off, xy->x_label_len)
                         : -1;
    xy->y_label_at = xy->y_label_len
                         ? eli_diagram__copy_string(t, lx->text, xy->y_label_off, xy->y_label_len)
                         : -1;
    xy->title_at = xy->title_len
                       ? eli_diagram__copy_string(t, lx->text, xy->title_off, xy->title_len)
                       : -1;
}

/**
 * Parse an xy chart whose header the lexer is on (cursor after "xychart-beta").
 *
 * Thread-safe: no  Reentrant: yes
 */
static inline void eli_diagram__xy_parse(eli_diagram__lex *lx, eli_diagram__xy *xy)
{
    eli_diagram__skip_spaces(lx);
    xy->horizontal = eli_diagram__at_word(lx, "horizontal");
    if (xy->horizontal)
        lx->pos += 10;
    if (!eli_diagram__at_end(lx))
        eli_diagram__error(lx, lx->pos, "expected 'horizontal' or the end of the line");
    eli_diagram__lex_end_statement(lx);
    while (eli_diagram__lex_next(lx)) {
        eli_diagram__xy_statement(lx, xy);
        eli_diagram__lex_end_statement(lx);
    }
    if (lx->errors->count == 0 && xy->series.count == 0) {
        eli_diagram__error(lx, 0, "no bar or line series");
        return;
    }
    eli_diagram__xy_finish(lx, xy);
}

/** A label from the model's label_text, or NULL. */
static inline const char *eli_diagram__xy_text(const eli_diagram__xy *xy, int at)
{
    return at >= 0 ? (const char *)xy->label_text.data + at : NULL;
}

/**
 * Draw an xy chart as a chart widget with the diagram's id: the title (if any)
 * as a text line, then eli_chart_begin / series / eli_chart_end.
 *
 * @return  true when the chart drew.
 */
static inline bool eli_diagram__xy_draw(const char *label, const eli_diagram__xy *xy, eli_vec2 size)
{
    const char *title = eli_diagram__xy_text(xy, xy->title_at);
    if (title != NULL)
        eli_text("%s", title);
    eli_chart_flags flags = xy->horizontal ? ELI_CHART_HORIZONTAL : ELI_CHART_NONE;
    if (xy->series.count < 2)
        flags |= ELI_CHART_NO_LEGEND;
    if (!eli_chart_begin(label, size, flags))
        return false;
    const char *xl = eli_diagram__xy_text(xy, xy->x_label_at);
    const char *yl = eli_diagram__xy_text(xy, xy->y_label_at);
    eli_chart_axes(xy->horizontal ? yl : xl, xy->horizontal ? xl : yl, ELI_CHART_AXIS_NONE,
                   ELI_CHART_AXIS_NONE);
    const char *const *names = (const char *const *)xy->name_ptrs.data;
    eli_chart_set_categories(names, xy->category_count);
    if (xy->y_range) {
        if (xy->horizontal)
            eli_chart_set_x_domain(xy->y_lo, xy->y_hi);
        else
            eli_chart_set_y_domain(xy->y_lo, xy->y_hi);
    }
    const double *values = (const double *)xy->values.data;
    for (int k = 0; k < xy->series.count; k++) {
        const eli_diagram__xy_series *s = &ELI_DIAGRAM__AT(xy->series, eli_diagram__xy_series, k);
        const char *name = names[xy->category_count + k];
        if (s->line)
            eli_chart_line(name, NULL, values + s->first, s->count, NULL);
        else
            eli_chart_bars(name, values + s->first, NULL, NULL, s->count, NULL);
    }
    eli_chart_end();
    return true;
}

#endif /* ELI_DIAGRAM_ELI_DIAGRAM_XYCHART_H */
