/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_test_trace.h
 * @brief Golden draw-list traces for widget tests. A trace is the geometry one
 *        widget appended to a draw list, as text: per command the clip rect and
 *        the element count inside the range, per vertex the position rounded
 *        to 1/8 px and the packed colour, then the index count and an FNV-1a
 *        hash of the indices (relative to the first vertex). Comparing it with
 *        tests/goldens/<suite>/<name>.txt catches any geometry change.
 *
 * ELI_UPDATE_GOLDENS=1 rewrites the goldens. On a mismatch the actual trace is
 * written to ELI_TEST_OUT_DIR/<name>.trace and the first differing line printed.
 *
 * @status Test infrastructure (charts).
 * @issues None
 * @todo None
 */
#ifndef ELI_TEST_TRACE_H
#define ELI_TEST_TRACE_H

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <eli/elimgui.h>

#ifndef ELI_TEST_ROOT
#define ELI_TEST_ROOT "tests"
#endif

/** A position in a draw list: where a widget's geometry starts. */
typedef struct test_trace_mark {
    uint32_t vtx;
    uint32_t idx;
} test_trace_mark;

/** Mark the current end of a draw list. */
static inline test_trace_mark test_trace_mark_now(const eli_draw_list *dl)
{
    test_trace_mark m = { dl->vtx_count, dl->idx_count };
    return m;
}

/** Growable text buffer for a trace. */
typedef struct test_trace_buf {
    char *data;
    size_t len, cap;
} test_trace_buf;

static inline void test_trace_printf(test_trace_buf *b, const char *fmt, ...)
{
    char line[256];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    if (n < 0)
        return;
    if (b->len + (size_t)n + 1 > b->cap) {
        b->cap = (b->len + (size_t)n + 1) * 2;
        b->data = (char *)realloc(b->data, b->cap);
    }
    memcpy(b->data + b->len, line, (size_t)n + 1);
    b->len += (size_t)n;
}

/** A coordinate rounded to 1/8 px (absorbs last-ulp libm differences). */
static inline double test_trace_round(float v)
{
    double r = (double)v * 8.0;
    r = (r < 0.0) ? -(double)(long long)(-r + 0.5) : (double)(long long)(r + 0.5);
    return r / 8.0 + 0.0;
}

/** Serialise the geometry appended to dl since mark. Caller frees ->data. */
static inline test_trace_buf test_trace_capture(const eli_draw_list *dl, test_trace_mark m)
{
    test_trace_buf b = { NULL, 0, 0 };
    for (uint32_t c = 0; c < dl->cmd_count; c++) {
        const eli_draw_cmd *cmd = &dl->cmds[c];
        uint32_t lo = cmd->idx_offset, hi = cmd->idx_offset + cmd->elem_count;
        if (hi <= m.idx || cmd->elem_count == 0)
            continue;
        uint32_t in = hi - (lo > m.idx ? lo : m.idx);
        test_trace_printf(&b, "cmd clip %g %g %g %g elems %u\n",
                          test_trace_round(cmd->clip_rect.x), test_trace_round(cmd->clip_rect.y),
                          test_trace_round(cmd->clip_rect.w), test_trace_round(cmd->clip_rect.h),
                          in);
    }
    for (uint32_t v = m.vtx; v < dl->vtx_count; v++) {
        const eli_draw_vert *vt = &dl->vtx[v];
        test_trace_printf(&b, "v %g %g %08X\n", test_trace_round(vt->x),
                          test_trace_round(vt->y), (unsigned)vt->col);
    }
    uint32_t h = 2166136261u;
    for (uint32_t i = m.idx; i < dl->idx_count; i++) {
        uint32_t rel = (uint32_t)dl->idx[i] - m.vtx;
        for (int k = 0; k < 4; k++) {
            h ^= (rel >> (8 * k)) & 0xFFu;
            h *= 16777619u;
        }
    }
    test_trace_printf(&b, "idx %u fnv %08X\n", dl->idx_count - m.idx, (unsigned)h);
    return b;
}

/** Read a whole file, or NULL. Caller frees. */
static inline char *test_trace_read_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (f == NULL)
        return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *data = (char *)malloc((size_t)n + 1);
    size_t got = fread(data, 1, (size_t)n, f);
    data[got] = '\0';
    fclose(f);
    return data;
}

/** Write text to a file; false on failure. */
static inline bool test_trace_write_file(const char *path, const char *text, size_t len)
{
    FILE *f = fopen(path, "wb");
    if (f == NULL)
        return false;
    bool ok = fwrite(text, 1, len, f) == len;
    fclose(f);
    return ok;
}

/** Print the first line where two traces differ. */
static inline void test_trace_report_diff(const char *want, const char *got)
{
    int line = 1;
    while (*want && *got && *want == *got) {
        if (*want == '\n')
            line++;
        want++;
        got++;
    }
    while (line > 1 && want[-1] != '\n') { want--; got--; }
    fprintf(stderr, "  trace differs at line %d\n    want: %.*s\n    got:  %.*s\n", line,
            (int)strcspn(want, "\n"), want, (int)strcspn(got, "\n"), got);
}

/**
 * Compare the geometry appended since mark with goldens/<suite>/<name>.txt.
 *
 * @return  true when it matches (or the golden was rewritten).
 */
static inline bool test_trace_check(const eli_draw_list *dl, test_trace_mark m, const char *suite,
                                    const char *name)
{
    char path[1024];
    snprintf(path, sizeof(path), "%s/goldens/%s/%s.txt", ELI_TEST_ROOT, suite, name);
    test_trace_buf b = test_trace_capture(dl, m);
    const char *got = b.data ? b.data : "";
    bool ok;
    const char *update = getenv("ELI_UPDATE_GOLDENS");
    if (update != NULL && update[0] == '1') {
        ok = test_trace_write_file(path, got, b.len);
        if (!ok)
            fprintf(stderr, "  cannot write %s\n", path);
    } else {
        char *want = test_trace_read_file(path);
        ok = want != NULL && strcmp(want, got) == 0;
        if (want == NULL) {
            fprintf(stderr, "  missing golden %s (run with ELI_UPDATE_GOLDENS=1)\n", path);
        } else if (!ok) {
            char out[1024];
            snprintf(out, sizeof(out), "%s/%s.trace", ELI_TEST_OUT_DIR, name);
            test_trace_write_file(out, got, b.len);
            fprintf(stderr, "  golden %s differs (actual: %s)\n", path, out);
            test_trace_report_diff(want, got);
        }
        free(want);
    }
    free(b.data);
    return ok;
}

#endif /* ELI_TEST_TRACE_H */
