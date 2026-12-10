/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_diagram_flowchart_layout.h
 * @brief Layered flowchart layout, deterministic and iterative (no recursion on
 *        the input): break cycles by reversing DFS back edges, rank nodes by
 *        longest path, chain long edges through virtual nodes, order each rank
 *        by alternating barycenter sweeps, place ranks and nodes, then route
 *        edges through their chains, clipped to the node outlines.
 *
 * Coordinates are layout pixels at the current font size; the widget scales
 * them at draw time.
 *
 * @status Diagram flowchart.
 * @issues None
 * @todo None
 */
#ifndef ELI_DIAGRAM_ELI_DIAGRAM_FLOWCHART_LAYOUT_H
#define ELI_DIAGRAM_ELI_DIAGRAM_FLOWCHART_LAYOUT_H

#include "eli_diagram_flowchart_parse.h"

#include "../font/eli_font.h"

/** Barycenter sweeps when ordering ranks. */
#define ELI_DIAGRAM_SWEEPS 8

/** One laid-out node: real (node >= 0) or a virtual bend of a long edge. */
typedef struct eli_diagram__lnode {
    float x, y;              /* centre */
    float w, h;
    int rank;
    int order;               /* position inside its rank */
    int node;                /* flowchart node index, -1 for virtual */
    float key;               /* sort key during ordering */
} eli_diagram__lnode;

/** One routed edge: points[first .. first + count), its label centre and size. */
typedef struct eli_diagram__lpath {
    int first, count;
    eli_vec2 label_at;
    eli_vec2 label_size;
} eli_diagram__lpath;

/** A flowchart layout, kept with its cache entry. */
typedef struct eli_diagram__flow_layout {
    eli_diagram__vec lnodes;   /* eli_diagram__lnode: node i first, then virtual   */
    eli_diagram__vec chains;   /* int: lnode indices along each edge, edge by edge */
    eli_diagram__vec chain_at; /* int: start of each edge's chain (edges + 1)      */
    eli_diagram__vec paths;    /* eli_diagram__lpath per edge                      */
    eli_diagram__vec points;   /* eli_vec2                                         */
    eli_diagram__vec ints;     /* int scratch                                      */
    float width, height;
    bool too_large;            /* past ELI_DIAGRAM_MAX_LAYOUT                       */
} eli_diagram__flow_layout;

/** Free a layout. */
static inline void eli_diagram__layout_free(eli_diagram__flow_layout *l)
{
    eli_diagram__vec_free(&l->lnodes);
    eli_diagram__vec_free(&l->chains);
    eli_diagram__vec_free(&l->chain_at);
    eli_diagram__vec_free(&l->paths);
    eli_diagram__vec_free(&l->points);
    eli_diagram__vec_free(&l->ints);
}

/** Size a node's shape around its text. */
static inline eli_vec2 eli_diagram__node_size(const char *text, int len, int shape, float fs)
{
    eli_vec2 ts = eli_calc_text_size(text, text + len);
    float w = ts.x + fs * 1.8f, h = ts.y + fs * 1.2f;
    if (shape == ELI_DIAGRAM_SHAPE_DIAMOND) {
        w = ts.x * 1.4f + fs * 2.0f;
        h = ts.y * 2.0f + fs * 1.4f;
    } else if (shape == ELI_DIAGRAM_SHAPE_CIRCLE) {
        w = h = eli_max_f(ts.x, ts.y) + fs * 1.4f;
    } else if (shape == ELI_DIAGRAM_SHAPE_STADIUM) {
        w += h * 0.5f;
    } else if (shape == ELI_DIAGRAM_SHAPE_SUBROUTINE) {
        w += fs;
    }
    return eli_make_vec2(floorf(w), floorf(h));
}

/**
 * Mark the edges to reverse so the graph is acyclic: a DFS from every node in
 * definition order (explicit stack) reverses each edge into a node still on the
 * stack. Self-loops are left out of ranking entirely (rev = 2).
 *
 * @param rev  Out: per edge 0 keep, 1 reverse, 2 self-loop.
 * @return     false when scratch fails.
 */
static inline bool eli_diagram__break_cycles(const eli_diagram__flow *f, eli_diagram__vec *ints,
                                             int *rev)
{
    int n = f->nodes.count, m = f->edges.count;
    if (!eli_diagram__vec_resize(ints, sizeof(int), 4 * n + m + 1))
        return false;
    int *color = (int *)ints->data, *stack = color + n, *next = stack + n, *start = next + n;
    int *list = start + n + 1;
    memset(start, 0, sizeof(int) * (size_t)(n + 1));
    for (int e = 0; e < m; e++)
        start[ELI_DIAGRAM__AT(f->edges, eli_diagram__flow_edge, e).from + 1]++;
    for (int i = 0; i < n; i++)
        start[i + 1] += start[i];
    for (int i = 0; i < n; i++)
        next[i] = start[i];
    for (int e = 0; e < m; e++)
        list[next[ELI_DIAGRAM__AT(f->edges, eli_diagram__flow_edge, e).from]++] = e;
    memset(color, 0, sizeof(int) * (size_t)n);
    for (int i = 0; i < n; i++)
        next[i] = start[i];
    for (int root = 0; root < n; root++) {
        if (color[root] != 0)
            continue;
        int sp = 0;
        stack[sp++] = root;
        color[root] = 1;
        while (sp > 0) {
            int u = stack[sp - 1];
            if (next[u] == start[u + 1]) {
                color[u] = 2;
                sp--;
                continue;
            }
            int e = list[next[u]++];
            int v = ELI_DIAGRAM__AT(f->edges, eli_diagram__flow_edge, e).to;
            rev[e] = (v == u) ? 2 : (color[v] == 1 ? 1 : 0);
            if (color[v] == 0) {
                color[v] = 1;
                stack[sp++] = v;
            }
        }
    }
    return true;
}

/**
 * Longest-path ranks over the acyclic orientation (Kahn's order, sources in
 * definition order). Returns the highest rank, or -1 when scratch fails.
 */
static inline int eli_diagram__rank(const eli_diagram__flow *f, eli_diagram__vec *ints,
                                    const int *rev, int *rank)
{
    int n = f->nodes.count, m = f->edges.count;
    if (!eli_diagram__vec_resize(ints, sizeof(int), 2 * n))
        return -1;
    int *indeg = (int *)ints->data, *queue = indeg + n;
    memset(indeg, 0, sizeof(int) * (size_t)n);
    memset(rank, 0, sizeof(int) * (size_t)n);
    for (int e = 0; e < m; e++) {
        const eli_diagram__flow_edge *ed = &ELI_DIAGRAM__AT(f->edges, eli_diagram__flow_edge, e);
        if (rev[e] != 2)
            indeg[rev[e] ? ed->from : ed->to]++;
    }
    int head = 0, tail = 0, top = 0;
    for (int i = 0; i < n; i++)
        if (indeg[i] == 0)
            queue[tail++] = i;
    while (head < tail) {
        int u = queue[head++];
        for (int e = 0; e < m; e++) {
            const eli_diagram__flow_edge *ed =
                &ELI_DIAGRAM__AT(f->edges, eli_diagram__flow_edge, e);
            if (rev[e] == 2)
                continue;
            int a = rev[e] ? ed->to : ed->from, b = rev[e] ? ed->from : ed->to;
            if (a != u)
                continue;
            if (rank[u] + 1 > rank[b])
                rank[b] = rank[u] + 1;
            if (--indeg[b] == 0)
                queue[tail++] = b;
        }
        if (rank[u] > top)
            top = rank[u];
    }
    return top;
}

/** Append a laid-out node; NULL on the layout limit or allocation failure. */
static inline eli_diagram__lnode *eli_diagram__add_lnode(eli_diagram__flow_layout *l, int rank,
                                                         int node)
{
    if (l->lnodes.count >= ELI_DIAGRAM_MAX_LAYOUT) {
        l->too_large = true;
        return NULL;
    }
    eli_diagram__lnode *ln = (eli_diagram__lnode *)eli_diagram__vec_push(&l->lnodes, sizeof(*ln));
    if (ln != NULL) {
        ln->rank = rank;
        ln->node = node;
    }
    return ln;
}

/**
 * Create the real lnodes (sized from their text) and, for every edge spanning
 * more than one rank, a chain of virtual lnodes. Fills chains / chain_at.
 */
static inline bool eli_diagram__build_chains(const char *src, const eli_diagram__flow *f,
                                             eli_diagram__flow_layout *l, const int *rev,
                                             const int *rank, float fs)
{
    for (int i = 0; i < f->nodes.count; i++) {
        const eli_diagram__flow_node *n = &ELI_DIAGRAM__AT(f->nodes, eli_diagram__flow_node, i);
        eli_diagram__lnode *ln = eli_diagram__add_lnode(l, rank[i], i);
        if (ln == NULL)
            return false;
        eli_vec2 sz = eli_diagram__node_size(src + n->text_off, n->text_len, n->shape, fs);
        ln->w = sz.x;
        ln->h = sz.y;
    }
    for (int e = 0; e < f->edges.count; e++) {
        const eli_diagram__flow_edge *ed = &ELI_DIAGRAM__AT(f->edges, eli_diagram__flow_edge, e);
        int *at = (int *)eli_diagram__vec_push(&l->chain_at, sizeof(int));
        if (at == NULL)
            return false;
        *at = l->chains.count;
        int a = rev[e] == 1 ? ed->to : ed->from, b = rev[e] == 1 ? ed->from : ed->to;
        int *c = (int *)eli_diagram__vec_push(&l->chains, sizeof(int));
        if (c == NULL)
            return false;
        *c = a;
        for (int r = rank[a] + 1; rev[e] != 2 && r < rank[b]; r++) {
            if (eli_diagram__add_lnode(l, r, -1) == NULL)
                return false;
            c = (int *)eli_diagram__vec_push(&l->chains, sizeof(int));
            if (c == NULL)
                return false;
            *c = l->lnodes.count - 1;
        }
        c = (int *)eli_diagram__vec_push(&l->chains, sizeof(int));
        if (c == NULL)
            return false;
        *c = b;
    }
    int *end = (int *)eli_diagram__vec_push(&l->chain_at, sizeof(int));
    if (end == NULL)
        return false;
    *end = l->chains.count;
    return true;
}

/**
 * Stable merge sort of lnode indices by (key, order). `tmp` holds n ints.
 */
static inline void eli_diagram__sort_by_key(int *idx, int *tmp, int n, const eli_diagram__lnode *ln)
{
    for (int width = 1; width < n; width *= 2) {
        for (int lo = 0; lo < n; lo += 2 * width) {
            int mid = lo + width < n ? lo + width : n, hi = lo + 2 * width < n ? lo + 2 * width : n;
            int i = lo, j = mid, k = lo;
            while (i < mid && j < hi) {
                const eli_diagram__lnode *a = &ln[idx[i]], *b = &ln[idx[j]];
                bool take_b = b->key < a->key || (b->key == a->key && b->order < a->order);
                tmp[k++] = take_b ? idx[j++] : idx[i++];
            }
            while (i < mid)
                tmp[k++] = idx[i++];
            while (j < hi)
                tmp[k++] = idx[j++];
        }
        memcpy(idx, tmp, sizeof(int) * (size_t)n);
    }
}

/**
 * Order the lnodes of each rank: initial order by index, then alternating
 * down / up sweeps setting each lnode's key to the mean order of its chain
 * neighbours in the previous (down) or next (up) rank, and re-sorting. Leaves
 * the ranks' lnodes in order in l->ints: by_rank[n], then (after 2n ints)
 * rank_at[top + 2], for eli_diagram__place.
 */
static inline bool eli_diagram__order(eli_diagram__flow_layout *l, int top)
{
    int n = l->lnodes.count;
    eli_diagram__lnode *ln = (eli_diagram__lnode *)l->lnodes.data;
    if (!eli_diagram__vec_resize(&l->ints, sizeof(int), 3 * n + top + 2))
        return false;
    int *by_rank = (int *)l->ints.data, *tmp = by_rank + n, *sum_n = tmp + n;
    int *rank_at = sum_n + n;
    memset(rank_at, 0, sizeof(int) * (size_t)(top + 2));
    for (int i = 0; i < n; i++)
        rank_at[ln[i].rank + 1]++;
    for (int r = 0; r <= top; r++)
        rank_at[r + 1] += rank_at[r];
    /* Initial order inside each rank: lnode index order (definition, then virtual). */
    memcpy(tmp, rank_at, sizeof(int) * (size_t)(top + 1));
    for (int i = 0; i < n; i++) {
        int slot = tmp[ln[i].rank]++;
        by_rank[slot] = i;
        ln[i].order = slot - rank_at[ln[i].rank];
    }
    const int *chains = (const int *)l->chains.data, *chain_at = (const int *)l->chain_at.data;
    int edges = l->chain_at.count - 1;
    for (int sweep = 0; sweep < ELI_DIAGRAM_SWEEPS; sweep++) {
        bool down = (sweep % 2) == 0;
        for (int i = 0; i < n; i++) {
            ln[i].key = 0.0f;
            sum_n[i] = 0;
        }
        for (int e = 0; e < edges; e++) {
            for (int k = chain_at[e]; k + 1 < chain_at[e + 1]; k++) {
                int a = chains[k], b = chains[k + 1];
                if (a == b)
                    continue;
                int child = down ? b : a, parent = down ? a : b;
                ln[child].key += (float)ln[parent].order;
                sum_n[child]++;
            }
        }
        for (int i = 0; i < n; i++)
            ln[i].key = sum_n[i] ? ln[i].key / (float)sum_n[i] : (float)ln[i].order;
        for (int r = 0; r <= top; r++) {
            int cnt = rank_at[r + 1] - rank_at[r];
            eli_diagram__sort_by_key(by_rank + rank_at[r], tmp, cnt, ln);
            for (int j = 0; j < cnt; j++)
                ln[by_rank[rank_at[r] + j]].order = j;
        }
    }
    return true;
}

/**
 * Place ranks along the flow axis and nodes across it, centred per rank, then
 * map to the header's direction. Uses the rank lists eli_diagram__order left in
 * l->ints. Sets the layout's width and height.
 */
static inline void eli_diagram__place(eli_diagram__flow_layout *l, int top, int dir, float fs)
{
    int n = l->lnodes.count;
    eli_diagram__lnode *ln = (eli_diagram__lnode *)l->lnodes.data;
    const int *by_rank = (const int *)l->ints.data, *rank_at = by_rank + 3 * n;
    bool across_x = dir == ELI_DIAGRAM_DIR_TD || dir == ELI_DIAGRAM_DIR_BT;
    float rank_gap = fs * 3.0f, node_gap = fs * 1.8f, flow = 0.0f, widest = 0.0f;
    for (int r = 0; r <= top; r++) {
        float thick = 0.0f, span = 0.0f;
        for (int j = rank_at[r]; j < rank_at[r + 1]; j++) {
            const eli_diagram__lnode *v = &ln[by_rank[j]];
            thick = eli_max_f(thick, across_x ? v->h : v->w);
            span += (across_x ? v->w : v->h) + (j > rank_at[r] ? node_gap : 0.0f);
        }
        widest = eli_max_f(widest, span);
        for (int j = rank_at[r]; j < rank_at[r + 1]; j++)
            ln[by_rank[j]].y = flow + thick * 0.5f;      /* along the flow, mapped below */
        flow += thick + rank_gap;
    }
    float flow_len = eli_max_f(flow - rank_gap, 0.0f);
    for (int r = 0; r <= top; r++) {
        float span = 0.0f;
        for (int j = rank_at[r]; j < rank_at[r + 1]; j++)
            span += (across_x ? ln[by_rank[j]].w : ln[by_rank[j]].h) +
                    (j > rank_at[r] ? node_gap : 0.0f);
        float cursor = (widest - span) * 0.5f;
        for (int j = rank_at[r]; j < rank_at[r + 1]; j++) {
            eli_diagram__lnode *v = &ln[by_rank[j]];
            float ext = across_x ? v->w : v->h;
            v->x = cursor + ext * 0.5f;                  /* across the flow, mapped below */
            cursor += ext + node_gap;
        }
    }
    for (int i = 0; i < n; i++) {
        float across = ln[i].x, along = ln[i].y;
        if (dir == ELI_DIAGRAM_DIR_BT || dir == ELI_DIAGRAM_DIR_RL)
            along = flow_len - along;
        ln[i].x = across_x ? across : along;
        ln[i].y = across_x ? along : across;
    }
    l->width = across_x ? widest : flow_len;
    l->height = across_x ? flow_len : widest;
}

/**
 * Where the ray from a node's centre toward p leaves its outline (rect-like
 * shapes, circle, diamond).
 */
static inline eli_vec2 eli_diagram__clip_to_node(const eli_diagram__lnode *v, int shape,
                                                 eli_vec2 p)
{
    float dx = p.x - v->x, dy = p.y - v->y, hw = v->w * 0.5f, hh = v->h * 0.5f;
    if (v->node < 0 || (dx == 0.0f && dy == 0.0f))
        return eli_make_vec2(v->x, v->y);
    float t;
    if (shape == ELI_DIAGRAM_SHAPE_CIRCLE)
        t = hw / sqrtf(dx * dx + dy * dy);
    else if (shape == ELI_DIAGRAM_SHAPE_DIAMOND)
        t = 1.0f / (fabsf(dx) / hw + fabsf(dy) / hh);
    else
        t = fminf(dx != 0.0f ? hw / fabsf(dx) : FLT_MAX, dy != 0.0f ? hh / fabsf(dy) : FLT_MAX);
    if (t > 1.0f)
        t = 1.0f;
    return eli_make_vec2(v->x + dx * t, v->y + dy * t);
}

/** The point halfway along a polyline (by length). */
static inline eli_vec2 eli_diagram__midpoint(const eli_vec2 *pts, int n)
{
    float total = 0.0f;
    for (int i = 0; i + 1 < n; i++)
        total += hypotf(pts[i + 1].x - pts[i].x, pts[i + 1].y - pts[i].y);
    float half = total * 0.5f;
    for (int i = 0; i + 1 < n; i++) {
        float seg = hypotf(pts[i + 1].x - pts[i].x, pts[i + 1].y - pts[i].y);
        if (seg >= half && seg > 0.0f) {
            float t = half / seg;
            return eli_make_vec2(pts[i].x + (pts[i + 1].x - pts[i].x) * t,
                                 pts[i].y + (pts[i + 1].y - pts[i].y) * t);
        }
        half -= seg;
    }
    return pts[0];
}

/** A self-loop on a node's right side: four points out and back. */
static inline bool eli_diagram__self_loop(eli_diagram__flow_layout *l, const eli_diagram__lnode *v,
                                          float fs)
{
    float r = v->x + v->w * 0.5f, d = fs;
    eli_vec2 loop[4] = { eli_make_vec2(r, v->y - d * 0.5f),
                         eli_make_vec2(r + d * 1.5f, v->y - d * 0.5f),
                         eli_make_vec2(r + d * 1.5f, v->y + d * 0.5f),
                         eli_make_vec2(r, v->y + d * 0.5f) };
    for (int k = 0; k < 4; k++) {
        eli_vec2 *p = (eli_vec2 *)eli_diagram__vec_push(&l->points, sizeof(*p));
        if (p == NULL)
            return false;
        *p = loop[k];
    }
    return true;
}

/**
 * Route every edge through its chain's centres, clip both ends to the node
 * outlines, orient the points from the edge's own `from` to `to`, and place its
 * label at the middle of the path.
 */
static inline bool eli_diagram__route(const char *src, const eli_diagram__flow *f,
                                      eli_diagram__flow_layout *l, const int *rev, float fs)
{
    const eli_diagram__lnode *ln = (const eli_diagram__lnode *)l->lnodes.data;
    const int *chains = (const int *)l->chains.data, *chain_at = (const int *)l->chain_at.data;
    for (int e = 0; e < f->edges.count; e++) {
        const eli_diagram__flow_edge *ed = &ELI_DIAGRAM__AT(f->edges, eli_diagram__flow_edge, e);
        eli_diagram__lpath *path =
            (eli_diagram__lpath *)eli_diagram__vec_push(&l->paths, sizeof(*path));
        if (path == NULL)
            return false;
        path->first = l->points.count;
        if (rev[e] == 2) {
            if (!eli_diagram__self_loop(l, &ln[ed->from], fs))
                return false;
        } else {
            for (int k = chain_at[e]; k < chain_at[e + 1]; k++) {
                eli_vec2 *p = (eli_vec2 *)eli_diagram__vec_push(&l->points, sizeof(*p));
                if (p == NULL)
                    return false;
                *p = eli_make_vec2(ln[chains[k]].x, ln[chains[k]].y);
            }
        }
        path->count = l->points.count - path->first;
        eli_vec2 *pts = &ELI_DIAGRAM__AT(l->points, eli_vec2, path->first);
        if (rev[e] == 1) {
            for (int i = 0, j = path->count - 1; i < j; i++, j--) {
                eli_vec2 t = pts[i];
                pts[i] = pts[j];
                pts[j] = t;
            }
        }
        if (rev[e] != 2) {
            int shape_from = ELI_DIAGRAM__AT(f->nodes, eli_diagram__flow_node, ed->from).shape;
            int shape_to = ELI_DIAGRAM__AT(f->nodes, eli_diagram__flow_node, ed->to).shape;
            int c = path->count;
            pts[0] = eli_diagram__clip_to_node(&ln[ed->from], shape_from, pts[1]);
            pts[c - 1] = eli_diagram__clip_to_node(&ln[ed->to], shape_to, pts[c - 2]);
        }
        path->label_at = eli_diagram__midpoint(pts, path->count);
        const char *label = src + ed->label_off;
        path->label_size = ed->label_len > 0 ? eli_calc_text_size(label, label + ed->label_len)
                                             : eli_make_vec2(0.0f, 0.0f);
    }
    return true;
}

/**
 * Lay out a parsed flowchart. On false the layout is unusable: too_large is set
 * when it passed ELI_DIAGRAM_MAX_LAYOUT nodes, else memory ran out.
 *
 * @param src  The cached source text (labels are slices of it).
 * @param fs   Font size, which scales padding and gaps.
 *
 * Thread-safe: no  Reentrant: no
 */
static inline bool eli_diagram__flow_layout_run(const char *src, const eli_diagram__flow *f,
                                                eli_diagram__flow_layout *l, float fs)
{
    l->lnodes.count = l->chains.count = l->chain_at.count = 0;
    l->paths.count = l->points.count = 0;
    l->too_large = false;
    int n = f->nodes.count, m = f->edges.count;
    eli_diagram__vec meta = {0};
    if (!eli_diagram__vec_resize(&meta, sizeof(int), m + n + 1))
        return false;
    int *rev = (int *)meta.data, *rank = rev + m;
    bool ok = eli_diagram__break_cycles(f, &l->ints, rev);
    int top = ok ? eli_diagram__rank(f, &l->ints, rev, rank) : -1;
    ok = top >= 0 && eli_diagram__build_chains(src, f, l, rev, rank, fs) &&
         eli_diagram__order(l, top);
    if (ok) {
        eli_diagram__place(l, top, f->dir, fs);
        ok = eli_diagram__route(src, f, l, rev, fs);
    }
    eli_diagram__vec_free(&meta);
    return ok;
}

#endif /* ELI_DIAGRAM_ELI_DIAGRAM_FLOWCHART_LAYOUT_H */
