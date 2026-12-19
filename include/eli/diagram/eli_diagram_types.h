/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_diagram_types.h
 * @brief Public diagram types: flags, limits, the error record, and the
 *        growable index-based array every diagram model is built from (all
 *        memory through eli_mem, kept per cache entry, no pointers between
 *        elements so a grown array needs no fixups).
 *
 * @status Diagram core.
 * @issues None
 * @todo None
 */
#ifndef ELI_DIAGRAM_ELI_DIAGRAM_TYPES_H
#define ELI_DIAGRAM_ELI_DIAGRAM_TYPES_H

#include "../core/eli_platform.h"
#include "../util/eli_mem.h"

/* ---------------------------------------------------------------------------
 * Limits (past them the text is an error and nothing is drawn)
 * --------------------------------------------------------------------------- */

#define ELI_DIAGRAM_MAX_TEXT    65536  /* bytes of diagram text                  */
#define ELI_DIAGRAM_MAX_NODES   512    /* flowchart nodes                        */
#define ELI_DIAGRAM_MAX_EDGES   2048   /* flowchart edges                        */
#define ELI_DIAGRAM_MAX_LABEL   256    /* bytes per label                        */
#define ELI_DIAGRAM_MAX_ERRORS  64     /* errors kept per text                   */
#define ELI_DIAGRAM_MAX_LAYOUT  8192   /* nodes + virtual nodes in a layout      */
#define ELI_DIAGRAM_ERROR_LINES 5      /* errors shown in the inline error box   */

/** eli_diagram_ex flags. */
typedef int eli_diagram_flags;
enum eli_diagram_flags_ {
    ELI_DIAGRAM_NONE             = 0,
    ELI_DIAGRAM_NO_ERRORS_INLINE = 1 << 0,  /* draw nothing on error; read eli_diagram_errors */
    ELI_DIAGRAM_FIT              = 1 << 1   /* scale to the given size both ways              */
};

/** One parse error: 1-based line and column of the offending text. */
typedef struct eli_diagram_error {
    int line;
    int col;
    char message[96];
} eli_diagram_error;

/* ---------------------------------------------------------------------------
 * Growable array
 * --------------------------------------------------------------------------- */

/** A growable array of fixed-size elements (elements refer to each other by index). */
typedef struct eli_diagram__vec {
    void *data;
    int count;
    int cap;
} eli_diagram__vec;

/**
 * Room for one more element of `elem` bytes; returns its address (zeroed) or
 * NULL when the allocator refuses.
 */
static inline void *eli_diagram__vec_push(eli_diagram__vec *v, size_t elem)
{
    if (v->count >= v->cap) {
        int cap = v->cap ? v->cap * 2 : 16;
        void *grown = eli_mem_realloc(v->data, (size_t)v->cap * elem, (size_t)cap * elem);
        if (grown == NULL)
            return NULL;
        v->data = grown;
        v->cap = cap;
    }
    void *slot = (char *)v->data + (size_t)v->count * elem;
    memset(slot, 0, elem);
    v->count++;
    return slot;
}

/** Make room for at least n elements and set count to n (contents unspecified). */
static inline bool eli_diagram__vec_resize(eli_diagram__vec *v, size_t elem, int n)
{
    if (n > v->cap) {
        void *grown = eli_mem_realloc(v->data, (size_t)v->cap * elem, (size_t)n * elem);
        if (grown == NULL)
            return false;
        v->data = grown;
        v->cap = n;
    }
    v->count = n;
    return true;
}

/** Free an array's storage. */
static inline void eli_diagram__vec_free(eli_diagram__vec *v)
{
    eli_mem_free(v->data);
    v->data = NULL;
    v->count = v->cap = 0;
}

/** Typed element access. */
#define ELI_DIAGRAM__AT(vec, type, i) (((type *)(vec).data)[i])

#endif /* ELI_DIAGRAM_ELI_DIAGRAM_TYPES_H */
