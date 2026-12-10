/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_diagram_cache.h
 * @brief The diagram cache: explicit retained state per widget id. An entry
 *        keeps a copy of the text, its parse (model + errors) and its layout,
 *        so a frame with unchanged text only draws. Text changes re-parse;
 *        font changes re-lay out. Entries not drawn for
 *        io.config_memory_compact_frames frames are freed; eli_diagram_shutdown
 *        frees everything.
 *
 * @status Diagram core.
 * @issues None
 * @todo None
 */
#ifndef ELI_DIAGRAM_ELI_DIAGRAM_CACHE_H
#define ELI_DIAGRAM_ELI_DIAGRAM_CACHE_H

#include "eli_diagram_flowchart_layout.h"
#include "eli_diagram_gantt_parse.h"
#include "eli_diagram_timeline.h"
#include "eli_diagram_xychart.h"

#include "../core/eli_context.h"
#include "../id/eli_id.h"

/** Diagram types the first keyword selects. */
typedef enum {
    ELI_DIAGRAM__KIND_NONE = 0,
    ELI_DIAGRAM__KIND_FLOWCHART,
    ELI_DIAGRAM__KIND_XYCHART,
    ELI_DIAGRAM__KIND_TIMELINE,
    ELI_DIAGRAM__KIND_GANTT
} eli_diagram__kind;

/** One cached diagram. */
typedef struct eli_diagram__entry {
    eli_id id;
    bool used;
    int last_frame;
    char *text;                       /* owned copy                  */
    int text_len;
    int kind;
    eli_diagram__vec errors;          /* eli_diagram_error           */
    eli_diagram__flow flow;
    eli_diagram__flow_layout layout;
    eli_diagram__xy xy;
    eli_diagram__timeline timeline;
    eli_diagram__gantt gantt;
    bool laid_out;
    const void *layout_font;          /* layout key: font and size   */
    float layout_size;
    int hovered;                      /* node under the pointer, -1  */
} eli_diagram__entry;

ELI_GLOBAL(eli_diagram__vec, g_eli_diagram_cache, {0});

/** Free everything an entry owns and mark its slot free. */
static inline void eli_diagram__entry_free(eli_diagram__entry *e)
{
    eli_mem_free(e->text);
    eli_diagram__vec_free(&e->errors);
    eli_diagram__flow_free(&e->flow);
    eli_diagram__layout_free(&e->layout);
    eli_diagram__xy_free(&e->xy);
    eli_diagram__timeline_free(&e->timeline);
    eli_diagram__gantt_free(&e->gantt);
    memset(e, 0, sizeof(*e));
}

/**
 * Free all cached diagrams. Called from the context's widget shutdown hook.
 *
 * Thread-safe: no  Reentrant: no
 */
static inline void eli_diagram_shutdown(void)
{
    for (int i = 0; i < g_eli_diagram_cache.count; i++)
        eli_diagram__entry_free(&ELI_DIAGRAM__AT(g_eli_diagram_cache, eli_diagram__entry, i));
    eli_diagram__vec_free(&g_eli_diagram_cache);
}

/** Free entries not drawn for io.config_memory_compact_frames frames (0 = never). */
static inline void eli_diagram__cache_compact(const eli_context *ctx)
{
    int keep = ctx->io.config_memory_compact_frames;
    if (keep <= 0)
        return;
    for (int i = 0; i < g_eli_diagram_cache.count; i++) {
        eli_diagram__entry *e = &ELI_DIAGRAM__AT(g_eli_diagram_cache, eli_diagram__entry, i);
        if (e->used && ctx->frame_count - e->last_frame > keep)
            eli_diagram__entry_free(e);
    }
}

/** The entry for `id`, or NULL. */
static inline eli_diagram__entry *eli_diagram__cache_find(eli_id id)
{
    for (int i = 0; i < g_eli_diagram_cache.count; i++) {
        eli_diagram__entry *e = &ELI_DIAGRAM__AT(g_eli_diagram_cache, eli_diagram__entry, i);
        if (e->used && e->id == id)
            return e;
    }
    return NULL;
}

/** The entry for `id`, created in a free slot when missing; NULL when memory runs out. */
static inline eli_diagram__entry *eli_diagram__cache_get(eli_id id)
{
    eli_diagram__entry *e = eli_diagram__cache_find(id);
    if (e != NULL)
        return e;
    for (int i = 0; i < g_eli_diagram_cache.count && e == NULL; i++)
        if (!ELI_DIAGRAM__AT(g_eli_diagram_cache, eli_diagram__entry, i).used)
            e = &ELI_DIAGRAM__AT(g_eli_diagram_cache, eli_diagram__entry, i);
    if (e == NULL)
        e = (eli_diagram__entry *)eli_diagram__vec_push(&g_eli_diagram_cache, sizeof(*e));
    if (e == NULL)
        return NULL;
    memset(e, 0, sizeof(*e));
    e->used = true;
    e->id = id;
    e->hovered = -1;
    return e;
}

/** Record one error on an entry (outside a lexer: limits, layout failures). */
static inline void eli_diagram__entry_error(eli_diagram__entry *e, int line, int col,
                                            const char *message)
{
    eli_diagram_error *err = (eli_diagram_error *)eli_diagram__vec_push(&e->errors, sizeof(*err));
    if (err == NULL)
        return;
    err->line = line;
    err->col = col;
    snprintf(err->message, sizeof(err->message), "%s", message);
}

/**
 * Parse the entry's text: the first statement's keyword picks the diagram type.
 */
static inline void eli_diagram__parse(eli_diagram__entry *e)
{
    eli_diagram__lex lx;
    eli_diagram__lex_init(&lx, e->text, e->text_len, &e->errors);
    if (!eli_diagram__lex_next(&lx)) {
        eli_diagram__entry_error(e, 1, 1, "empty diagram");
        return;
    }
    if (eli_diagram__at_word(&lx, "graph") || eli_diagram__at_word(&lx, "flowchart")) {
        e->kind = ELI_DIAGRAM__KIND_FLOWCHART;
        lx.pos += eli_diagram__at_word(&lx, "graph") ? 5 : 9;
        eli_diagram__flow_parse(&lx, &e->flow);
        return;
    }
    if (eli_diagram__at_word(&lx, "xychart-beta")) {
        e->kind = ELI_DIAGRAM__KIND_XYCHART;
        lx.pos += 12;
        eli_diagram__xy_parse(&lx, &e->xy);
        return;
    }
    if (eli_diagram__at_word(&lx, "timeline")) {
        e->kind = ELI_DIAGRAM__KIND_TIMELINE;
        lx.pos += 8;
        eli_diagram__timeline_parse(&lx, &e->timeline);
        return;
    }
    if (eli_diagram__at_word(&lx, "gantt")) {
        e->kind = ELI_DIAGRAM__KIND_GANTT;
        lx.pos += 5;
        eli_diagram__gantt_parse(&lx, &e->gantt);
        return;
    }
    int off = 0, len = 0;
    eli_diagram__read_ident(&lx, &off, &len);
    eli_diagram__error(&lx, lx.pos - len,
                       "unknown diagram type '%.*s' (flowchart, xychart-beta, timeline, gantt)",
                       len > 24 ? 24 : len, e->text + off);
}

/**
 * Give an entry its text. Unchanged text (same bytes) returns false and keeps
 * everything; changed text is copied and parsed, dropping the old model and
 * layout. Text over ELI_DIAGRAM_MAX_TEXT is an error without a copy.
 *
 * @return  true when the text changed.
 */
static inline bool eli_diagram__entry_set_text(eli_diagram__entry *e, const char *text, int len)
{
    if (e->text != NULL && e->text_len == len && memcmp(e->text, text, (size_t)len) == 0)
        return false;
    if (e->text == NULL && len > ELI_DIAGRAM_MAX_TEXT && e->text_len == len)
        return false;   /* still too long: the same error, no new work */
    eli_id id = e->id;
    int frame = e->last_frame;
    eli_diagram__entry_free(e);
    e->used = true;
    e->id = id;
    e->last_frame = frame;
    e->hovered = -1;
    if (len > ELI_DIAGRAM_MAX_TEXT) {
        e->text_len = len;
        eli_diagram__entry_error(e, 1, 1, "diagram text longer than 65536 bytes");
        return true;
    }
    e->text = (char *)eli_mem_alloc((size_t)len + 1);
    if (e->text == NULL) {
        eli_diagram__entry_error(e, 1, 1, "out of memory");
        return true;
    }
    memcpy(e->text, text, (size_t)len);
    e->text[len] = '\0';
    e->text_len = len;
    eli_diagram__parse(e);
    return true;
}

#endif /* ELI_DIAGRAM_ELI_DIAGRAM_CACHE_H */
