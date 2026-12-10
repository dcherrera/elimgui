/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_diagram_flowchart_parse.h
 * @brief Flowchart parser (the mermaid `graph` / `flowchart` subset): the
 *        direction header, nodes with six shapes, edges in five styles with
 *        `|label|` or `-- label -->` text, chains and `&` groups. Labels are
 *        slices of the cached text, so the model holds no strings of its own.
 *        The grammar is below the header.
 *
 * @status Diagram flowchart.
 * @issues None
 * @todo None
 */
#ifndef ELI_DIAGRAM_ELI_DIAGRAM_FLOWCHART_PARSE_H
#define ELI_DIAGRAM_ELI_DIAGRAM_FLOWCHART_PARSE_H

#include "eli_diagram_lex.h"

/*
 * Grammar, per statement:
 *   statement := group (edge group)*
 *   group     := node ('&' node)*
 *   node      := id (shape)?            id = [A-Za-z0-9_]+
 *   shape     := [t] (t) {t} ((t)) ([t]) [[t]]   t = text or "quoted text"
 *   edge      := '<'? arrow ('|' text '|')?   or  '--' text '-->' (and -. .-> / == ==>)
 *   arrow     := -->  ---  -.->  -.-  ==>  ===   (extra '-' / '=' allowed)
 */

/** Node shapes. */
typedef enum {
    ELI_DIAGRAM_SHAPE_RECT = 0,     /* [text]   */
    ELI_DIAGRAM_SHAPE_ROUND,        /* (text)   */
    ELI_DIAGRAM_SHAPE_DIAMOND,      /* {text}   */
    ELI_DIAGRAM_SHAPE_CIRCLE,       /* ((text)) */
    ELI_DIAGRAM_SHAPE_STADIUM,      /* ([text]) */
    ELI_DIAGRAM_SHAPE_SUBROUTINE    /* [[text]] */
} eli_diagram_shape;

/** Edge strokes. */
typedef enum {
    ELI_DIAGRAM_EDGE_SOLID = 0,
    ELI_DIAGRAM_EDGE_DOTTED,
    ELI_DIAGRAM_EDGE_THICK
} eli_diagram_edge_style;

/** Flow direction of the header. */
typedef enum {
    ELI_DIAGRAM_DIR_TD = 0,  /* top to bottom (TB is the same) */
    ELI_DIAGRAM_DIR_BT,
    ELI_DIAGRAM_DIR_LR,
    ELI_DIAGRAM_DIR_RL
} eli_diagram_dir;

/** One node; text is a slice of the cached source (the id when it has none). */
typedef struct eli_diagram__flow_node {
    int id_off, id_len;
    int text_off, text_len;
    int shape;
    bool shaped;             /* a shape was given (the first one wins) */
} eli_diagram__flow_node;

/** One edge between node indices; label is a slice of the source (len 0 = none). */
typedef struct eli_diagram__flow_edge {
    int from, to;
    int label_off, label_len;
    int style;
    bool head;               /* arrowhead at `to`   */
    bool tail;               /* arrowhead at `from` */
} eli_diagram__flow_edge;

/** A parsed flowchart. */
typedef struct eli_diagram__flow {
    int dir;
    eli_diagram__vec nodes;  /* eli_diagram__flow_node */
    eli_diagram__vec edges;  /* eli_diagram__flow_edge */
} eli_diagram__flow;

/** Free a flowchart model. */
static inline void eli_diagram__flow_free(eli_diagram__flow *f)
{
    eli_diagram__vec_free(&f->nodes);
    eli_diagram__vec_free(&f->edges);
}

/** Index of node `id`, adding it when new; -1 on the node limit (error recorded). */
static inline int eli_diagram__flow_node_index(eli_diagram__lex *lx, eli_diagram__flow *f,
                                               int off, int len)
{
    for (int i = 0; i < f->nodes.count; i++) {
        const eli_diagram__flow_node *n = &ELI_DIAGRAM__AT(f->nodes, eli_diagram__flow_node, i);
        if (n->id_len == len && memcmp(lx->text + n->id_off, lx->text + off, (size_t)len) == 0)
            return i;
    }
    if (f->nodes.count >= ELI_DIAGRAM_MAX_NODES) {
        eli_diagram__error(lx, off, "too many nodes (limit %d)", ELI_DIAGRAM_MAX_NODES);
        return -1;
    }
    eli_diagram__flow_node *n =
        (eli_diagram__flow_node *)eli_diagram__vec_push(&f->nodes, sizeof(*n));
    if (n == NULL) {
        eli_diagram__error(lx, off, "out of memory");
        return -1;
    }
    n->id_off = n->text_off = off;
    n->id_len = n->text_len = len;
    return f->nodes.count - 1;
}

/** Parse an optional shape after a node id; false on a malformed shape (error recorded). */
static inline bool eli_diagram__flow_shape(eli_diagram__lex *lx, eli_diagram__flow_node *n)
{
    static const struct { const char *open, *close; int shape; } shapes[] = {
        { "((", "))", ELI_DIAGRAM_SHAPE_CIRCLE },  { "([", "])", ELI_DIAGRAM_SHAPE_STADIUM },
        { "[[", "]]", ELI_DIAGRAM_SHAPE_SUBROUTINE }, { "[", "]", ELI_DIAGRAM_SHAPE_RECT },
        { "(", ")", ELI_DIAGRAM_SHAPE_ROUND },      { "{", "}", ELI_DIAGRAM_SHAPE_DIAMOND },
    };
    for (size_t k = 0; k < sizeof(shapes) / sizeof(shapes[0]); k++) {
        if (!eli_diagram__match(lx, shapes[k].open))
            continue;
        int off = 0, len = 0;
        if (!eli_diagram__read_until(lx, shapes[k].close, &off, &len))
            return false;
        if (!n->shaped) {
            n->shaped = true;
            n->shape = shapes[k].shape;
            if (len > 0) {
                n->text_off = off;
                n->text_len = len;
            }
        }
        return true;
    }
    return true;
}

/** Parse one node (id + optional shape); returns its index or -1 (error recorded). */
static inline int eli_diagram__parse_node(eli_diagram__lex *lx, eli_diagram__flow *f)
{
    eli_diagram__skip_spaces(lx);
    int off = 0, len = 0;
    if (!eli_diagram__read_ident(lx, &off, &len)) {
        eli_diagram__error(lx, lx->pos, "expected a node id");
        return -1;
    }
    int idx = eli_diagram__flow_node_index(lx, f, off, len);
    if (idx < 0)
        return -1;
    if (!eli_diagram__flow_shape(lx, &ELI_DIAGRAM__AT(f->nodes, eli_diagram__flow_node, idx)))
        return -1;
    return idx;
}

/** Count a run of `ch` at the cursor without consuming it. */
static inline int eli_diagram__run(const eli_diagram__lex *lx, char ch)
{
    int n = 0;
    while (eli_diagram__peek(lx, n) == ch)
        n++;
    return n;
}

/**
 * Parse the arrow part of an edge (after an optional '<'). Sets style / head /
 * and, for the "-- text -->" forms, the label. Returns false when the cursor is
 * not on an arrow.
 */
static inline bool eli_diagram__flow_arrow(eli_diagram__lex *lx, eli_diagram__flow_edge *e)
{
    char ch = eli_diagram__peek(lx, 0);
    if (ch == '-' && eli_diagram__peek(lx, 1) == '.') {
        e->style = ELI_DIAGRAM_EDGE_DOTTED;
        lx->pos += 2;
        if (eli_diagram__is_space(eli_diagram__peek(lx, 0))) {
            if (eli_diagram__read_until(lx, ".-", &e->label_off, &e->label_len))
                e->head = eli_diagram__match(lx, ">");
            return true;
        }
        while (eli_diagram__peek(lx, 0) == '.')
            lx->pos++;
        if (!eli_diagram__match(lx, "-"))
            return false;
        e->head = eli_diagram__match(lx, ">");
        return true;
    }
    if (ch != '-' && ch != '=')
        return false;
    int run = eli_diagram__run(lx, ch);
    e->style = ch == '=' ? ELI_DIAGRAM_EDGE_THICK : ELI_DIAGRAM_EDGE_SOLID;
    if (eli_diagram__peek(lx, run) == '>' && run >= 2) {
        lx->pos += run + 1;
        e->head = true;
        return true;
    }
    if (run >= 3) {
        lx->pos += run;
        return true;
    }
    if (run == 2 && eli_diagram__is_space(eli_diagram__peek(lx, 2))) {
        const char *close = ch == '=' ? "==" : "--";
        lx->pos += 2;
        if (!eli_diagram__read_until(lx, close, &e->label_off, &e->label_len))
            return true;
        while (eli_diagram__peek(lx, 0) == ch)
            lx->pos++;
        e->head = eli_diagram__match(lx, ">");
        return true;
    }
    return false;
}

/** Parse an edge token with its optional |label|; false when there is no edge here. */
static inline bool eli_diagram__parse_edge(eli_diagram__lex *lx, eli_diagram__flow_edge *e)
{
    eli_diagram__skip_spaces(lx);
    int start = lx->pos;
    memset(e, 0, sizeof(*e));
    e->tail = eli_diagram__match(lx, "<");
    if (!eli_diagram__flow_arrow(lx, e)) {
        lx->pos = start;
        return false;
    }
    if (lx->failed)
        return true;
    eli_diagram__skip_spaces(lx);
    if (eli_diagram__match(lx, "|"))
        eli_diagram__read_until(lx, "|", &e->label_off, &e->label_len);
    return true;
}

/** Group of up to 64 node indices joined by '&'. */
typedef struct eli_diagram__flow_group {
    int idx[64];
    int count;
} eli_diagram__flow_group;

/** Parse a '&' group of nodes; false on error (recorded). */
static inline bool eli_diagram__flow_group_parse(eli_diagram__lex *lx, eli_diagram__flow *f,
                                                 eli_diagram__flow_group *g)
{
    g->count = 0;
    do {
        int idx = eli_diagram__parse_node(lx, f);
        if (idx < 0)
            return false;
        if (g->count >= 64) {
            eli_diagram__error(lx, lx->pos, "more than 64 nodes joined by '&'");
            return false;
        }
        g->idx[g->count++] = idx;
        eli_diagram__skip_spaces(lx);
    } while (eli_diagram__match(lx, "&"));
    return true;
}

/** Add an edge from every node of `a` to every node of `b`; false on the edge limit. */
static inline bool eli_diagram__flow_connect(eli_diagram__lex *lx, eli_diagram__flow *f,
                                             const eli_diagram__flow_group *a,
                                             const eli_diagram__flow_group *b,
                                             const eli_diagram__flow_edge *proto)
{
    for (int i = 0; i < a->count; i++) {
        for (int j = 0; j < b->count; j++) {
            if (f->edges.count >= ELI_DIAGRAM_MAX_EDGES) {
                eli_diagram__error(lx, lx->pos, "too many edges (limit %d)",
                                   ELI_DIAGRAM_MAX_EDGES);
                return false;
            }
            eli_diagram__flow_edge *e =
                (eli_diagram__flow_edge *)eli_diagram__vec_push(&f->edges, sizeof(*e));
            if (e == NULL) {
                eli_diagram__error(lx, lx->pos, "out of memory");
                return false;
            }
            *e = *proto;
            e->from = a->idx[i];
            e->to = b->idx[j];
        }
    }
    return true;
}

/** Reject mermaid statements outside the subset with a clear message. */
static inline bool eli_diagram__flow_unsupported(eli_diagram__lex *lx)
{
    static const char *const words[] = { "subgraph", "end", "classDef", "class", "style",
                                         "click", "linkStyle", "direction" };
    for (size_t k = 0; k < sizeof(words) / sizeof(words[0]); k++) {
        if (eli_diagram__at_word(lx, words[k])) {
            eli_diagram__error(lx, lx->pos, "'%s' is not supported", words[k]);
            return true;
        }
    }
    return false;
}

/** Parse one statement: group (edge group)*. Errors are recorded; parsing goes on. */
static inline void eli_diagram__flow_statement(eli_diagram__lex *lx, eli_diagram__flow *f)
{
    if (eli_diagram__flow_unsupported(lx))
        return;
    eli_diagram__flow_group left, right;
    if (!eli_diagram__flow_group_parse(lx, f, &left))
        return;
    eli_diagram__flow_edge proto;
    while (!eli_diagram__at_end(lx)) {
        if (!eli_diagram__parse_edge(lx, &proto)) {
            eli_diagram__error(lx, lx->pos, "expected an edge (-->) or the end of the line");
            return;
        }
        if (lx->failed || !eli_diagram__flow_group_parse(lx, f, &right) ||
            !eli_diagram__flow_connect(lx, f, &left, &right, &proto))
            return;
        left = right;
    }
}

/** Parse the header's direction (after "graph" / "flowchart"); false on a bad one. */
static inline bool eli_diagram__flow_direction(eli_diagram__lex *lx, eli_diagram__flow *f)
{
    static const struct { const char *word; int dir; } dirs[] = {
        { "TD", ELI_DIAGRAM_DIR_TD }, { "TB", ELI_DIAGRAM_DIR_TD }, { "BT", ELI_DIAGRAM_DIR_BT },
        { "LR", ELI_DIAGRAM_DIR_LR }, { "RL", ELI_DIAGRAM_DIR_RL },
    };
    f->dir = ELI_DIAGRAM_DIR_TD;
    if (eli_diagram__at_end(lx))
        return true;
    for (size_t k = 0; k < sizeof(dirs) / sizeof(dirs[0]); k++) {
        if (eli_diagram__at_word(lx, dirs[k].word)) {
            lx->pos += 2;
            f->dir = dirs[k].dir;
            if (eli_diagram__at_end(lx))
                return true;
            break;
        }
    }
    eli_diagram__error(lx, lx->pos, "expected a direction: TD, TB, BT, LR or RL");
    return false;
}

/**
 * Parse a flowchart whose header statement the lexer is on (the cursor after
 * the "graph" / "flowchart" keyword). Every later statement is parsed; errors
 * go to the lexer's list.
 *
 * Thread-safe: no  Reentrant: yes
 */
static inline void eli_diagram__flow_parse(eli_diagram__lex *lx, eli_diagram__flow *f)
{
    eli_diagram__flow_direction(lx, f);
    eli_diagram__lex_end_statement(lx);
    while (eli_diagram__lex_next(lx)) {
        eli_diagram__flow_statement(lx, f);
        eli_diagram__lex_end_statement(lx);
    }
}

#endif /* ELI_DIAGRAM_ELI_DIAGRAM_FLOWCHART_PARSE_H */
