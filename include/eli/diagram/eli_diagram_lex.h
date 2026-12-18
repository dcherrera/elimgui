/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_diagram_lex.h
 * @brief Diagram text scanner: splits the text into statements (lines, or ';'
 *        outside quotes), skips blank and %% comment lines, and gives the
 *        parsers bounded cursor helpers (spaces, literals, identifiers, quoted
 *        and bracketed text) plus error recording with 1-based line and byte
 *        column.
 *
 * Every read is checked against the statement end; nothing recurses on the
 * input, so malformed or hostile text can only produce errors.
 *
 * @status Diagram core.
 * @issues None
 * @todo None
 */
#ifndef ELI_DIAGRAM_ELI_DIAGRAM_LEX_H
#define ELI_DIAGRAM_ELI_DIAGRAM_LEX_H

#include "eli_diagram_types.h"

#include <stdarg.h>
#include <stdio.h>

/** Scanner over one diagram text. */
typedef struct eli_diagram__lex {
    const char *text;
    int len;
    int pos;                 /* cursor inside the current statement   */
    int stmt_end;            /* end of the current statement          */
    int next;                /* where the next statement search starts */
    int line;                /* 1-based line of the current statement */
    int line_start;          /* byte offset of that line              */
    eli_diagram__vec *errors;
    bool failed;             /* the current statement has an error    */
} eli_diagram__lex;

/** Start scanning text[0, len), collecting errors into `errors`. */
static inline void eli_diagram__lex_init(eli_diagram__lex *lx, const char *text, int len,
                                         eli_diagram__vec *errors)
{
    memset(lx, 0, sizeof(*lx));
    lx->text = text;
    lx->len = len;
    lx->line = 1;
    lx->errors = errors;
}

/**
 * Record an error at byte offset `at` (in the current line) and mark the
 * statement failed. Errors past ELI_DIAGRAM_MAX_ERRORS are dropped.
 */
static inline void eli_diagram__error(eli_diagram__lex *lx, int at, const char *fmt, ...)
{
    lx->failed = true;
    if (lx->errors->count >= ELI_DIAGRAM_MAX_ERRORS)
        return;
    eli_diagram_error *e = (eli_diagram_error *)eli_diagram__vec_push(lx->errors, sizeof(*e));
    if (e == NULL)
        return;
    e->line = lx->line;
    e->col = (at < lx->line_start ? 0 : at - lx->line_start) + 1;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(e->message, sizeof(e->message), fmt, ap);
    va_end(ap);
}

/** True for a space or tab (and the '\r' of CRLF text). */
static inline bool eli_diagram__is_space(char ch)
{
    return ch == ' ' || ch == '\t' || ch == '\r';
}

/** True for an identifier character: [A-Za-z0-9_]. */
static inline bool eli_diagram__is_ident(char ch)
{
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
           ch == '_';
}

/**
 * Advance to the next non-blank, non-comment statement. A statement ends at a
 * newline, or at ';' outside double quotes. Sets pos / stmt_end / line.
 *
 * @return  false at the end of the text.
 */
static inline bool eli_diagram__lex_next(eli_diagram__lex *lx)
{
    while (lx->next < lx->len) {
        int begin = lx->next, i = begin;
        bool quoted = false;
        while (i < lx->len && lx->text[i] != '\n' && (quoted || lx->text[i] != ';')) {
            if (lx->text[i] == '"')
                quoted = !quoted;
            i++;
        }
        lx->next = i + 1;
        while (begin < i && eli_diagram__is_space(lx->text[begin]))
            begin++;
        int end = i;
        while (end > begin && eli_diagram__is_space(lx->text[end - 1]))
            end--;
        bool comment = end - begin >= 2 && lx->text[begin] == '%' && lx->text[begin + 1] == '%';
        if (end > begin && !comment) {
            lx->pos = begin;
            lx->stmt_end = end;
            lx->failed = false;
            return true;
        }
        if (i < lx->len && lx->text[i] == '\n') {
            lx->line++;
            lx->line_start = i + 1;
        }
    }
    return false;
}

/** Account for the newline that ended the statement just parsed. */
static inline void eli_diagram__lex_end_statement(eli_diagram__lex *lx)
{
    int i = lx->next - 1;
    if (i < lx->len && i >= 0 && lx->text[i] == '\n') {
        lx->line++;
        lx->line_start = i + 1;
    }
}

/** Skip spaces inside the statement. */
static inline void eli_diagram__skip_spaces(eli_diagram__lex *lx)
{
    while (lx->pos < lx->stmt_end && eli_diagram__is_space(lx->text[lx->pos]))
        lx->pos++;
}

/** The byte k ahead of the cursor, or '\0' past the statement end. */
static inline char eli_diagram__peek(const eli_diagram__lex *lx, int k)
{
    int i = lx->pos + k;
    return (i >= 0 && i < lx->stmt_end) ? lx->text[i] : '\0';
}

/** True at the end of the statement (after spaces). */
static inline bool eli_diagram__at_end(eli_diagram__lex *lx)
{
    eli_diagram__skip_spaces(lx);
    return lx->pos >= lx->stmt_end;
}

/** Consume `lit` if the cursor is on it. */
static inline bool eli_diagram__match(eli_diagram__lex *lx, const char *lit)
{
    int n = (int)strlen(lit);
    if (lx->pos + n > lx->stmt_end || memcmp(lx->text + lx->pos, lit, (size_t)n) != 0)
        return false;
    lx->pos += n;
    return true;
}

/** True when the cursor is on `lit` followed by a non-identifier byte (a keyword). */
static inline bool eli_diagram__at_word(const eli_diagram__lex *lx, const char *word)
{
    int n = (int)strlen(word);
    if (lx->pos + n > lx->stmt_end || memcmp(lx->text + lx->pos, word, (size_t)n) != 0)
        return false;
    return lx->pos + n == lx->stmt_end || !eli_diagram__is_ident(lx->text[lx->pos + n]);
}

/** Read an identifier ([A-Za-z0-9_]+) into off/len; false when there is none. */
static inline bool eli_diagram__read_ident(eli_diagram__lex *lx, int *off, int *len)
{
    int start = lx->pos;
    while (lx->pos < lx->stmt_end && eli_diagram__is_ident(lx->text[lx->pos]))
        lx->pos++;
    *off = start;
    *len = lx->pos - start;
    return *len > 0;
}

/**
 * Read label text up to `close`: a "quoted" string (then `close` must follow),
 * or the bytes before the first `close`. The result is trimmed. Errors on an
 * unterminated quote, a missing `close`, or a label over ELI_DIAGRAM_MAX_LABEL.
 */
static inline bool eli_diagram__read_until(eli_diagram__lex *lx, const char *close, int *off,
                                           int *len)
{
    eli_diagram__skip_spaces(lx);
    int start = lx->pos, n = (int)strlen(close);
    if (eli_diagram__peek(lx, 0) == '"') {
        int q = lx->pos + 1;
        while (q < lx->stmt_end && lx->text[q] != '"')
            q++;
        if (q >= lx->stmt_end) {
            eli_diagram__error(lx, start, "unterminated quote");
            return false;
        }
        *off = lx->pos + 1;
        *len = q - *off;
        lx->pos = q + 1;
        eli_diagram__skip_spaces(lx);
        if (!eli_diagram__match(lx, close)) {
            eli_diagram__error(lx, lx->pos, "expected '%s' after the quoted text", close);
            return false;
        }
    } else {
        int q = lx->pos;
        while (q + n <= lx->stmt_end && memcmp(lx->text + q, close, (size_t)n) != 0)
            q++;
        if (q + n > lx->stmt_end) {
            eli_diagram__error(lx, start, "missing '%s'", close);
            return false;
        }
        int end = q;
        while (end > start && eli_diagram__is_space(lx->text[end - 1]))
            end--;
        *off = start;
        *len = end - start;
        lx->pos = q + n;
    }
    if (*len > ELI_DIAGRAM_MAX_LABEL) {
        eli_diagram__error(lx, start, "label longer than %d bytes", ELI_DIAGRAM_MAX_LABEL);
        return false;
    }
    return true;
}

#endif /* ELI_DIAGRAM_ELI_DIAGRAM_LEX_H */
