/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_diagram_flowchart_draw.h
 * @brief Draw a laid-out flowchart into a draw list: edges (solid, dotted or
 *        thick, arrowheads at either end, labels on a background box), then the
 *        nodes in their six shapes with centred text. The hovered node and its
 *        edges are highlighted.
 *
 * @status Diagram flowchart.
 * @issues None
 * @todo None
 */
#ifndef ELI_DIAGRAM_ELI_DIAGRAM_FLOWCHART_DRAW_H
#define ELI_DIAGRAM_ELI_DIAGRAM_FLOWCHART_DRAW_H

#include "eli_diagram_flowchart_layout.h"

#include "../draw/eli_draw.h"
#include "../style/eli_style_color_utils.h"

/** Where and how big a diagram is drawn. */
typedef struct eli_diagram__view {
    eli_vec2 origin;         /* screen position of layout (0, 0) */
    float scale;             /* layout px -> screen px           */
    const eli_font *font;
    float font_size;         /* already scaled                    */
} eli_diagram__view;

/** A layout point on screen. */
static inline eli_vec2 eli_diagram__to_screen(const eli_diagram__view *v, eli_vec2 p)
{
    return eli_make_vec2(v->origin.x + p.x * v->scale, v->origin.y + p.y * v->scale);
}

/** Text centred on a screen point. */
static inline void eli_diagram__text_centered(eli_draw_list *dl, const eli_diagram__view *v,
                                              eli_vec2 c, const char *text, int len,
                                              eli_col32 col)
{
    eli_vec2 ts = eli_calc_text_size(text, text + len);
    ts.x *= v->scale;
    ts.y *= v->scale;
    eli_vec2 at = eli_make_vec2(floorf(c.x - ts.x * 0.5f), floorf(c.y - ts.y * 0.5f));
    eli_draw_list_add_text_ex(dl, v->font, v->font_size, at, col, text, text + len, 0.0f, NULL);
}

/** A filled arrowhead at `tip` pointing away from `from`. */
static inline void eli_diagram__arrowhead(eli_draw_list *dl, eli_vec2 from, eli_vec2 tip,
                                          float size, eli_col32 col)
{
    float dx = tip.x - from.x, dy = tip.y - from.y, d = sqrtf(dx * dx + dy * dy);
    if (d <= 0.0f)
        return;
    dx /= d;
    dy /= d;
    eli_vec2 base = eli_make_vec2(tip.x - dx * size, tip.y - dy * size);
    eli_vec2 a = eli_make_vec2(base.x - dy * size * 0.5f, base.y + dx * size * 0.5f);
    eli_vec2 b = eli_make_vec2(base.x + dy * size * 0.5f, base.y - dx * size * 0.5f);
    eli_draw_list_add_triangle_filled(dl, tip, a, b, col);
}

/** Draw one edge's stroke, arrowheads and label. */
static inline void eli_diagram__draw_edge(eli_draw_list *dl, const eli_diagram__view *v,
                                          const char *src, const eli_diagram__flow_edge *ed,
                                          const eli_diagram__lpath *path, const eli_vec2 *lpts,
                                          eli_col32 col)
{
    eli_vec2 pts[ELI_DIAGRAM_MAX_NODES + 4];
    int n = path->count < (int)(sizeof(pts) / sizeof(pts[0])) ? path->count
                                                              : (int)(sizeof(pts) / sizeof(pts[0]));
    for (int i = 0; i < n; i++)
        pts[i] = eli_diagram__to_screen(v, lpts[path->first + i]);
    if (n < 2)
        return;
    float thick = (ed->style == ELI_DIAGRAM_EDGE_THICK ? 2.5f : 1.0f) * eli_max_f(v->scale, 0.5f);
    float head = 7.0f * v->scale;
    if (ed->style == ELI_DIAGRAM_EDGE_DOTTED) {
        eli_draw_list_path_clear(dl);
        for (int i = 0; i < n; i++)
            eli_draw_list_path_line_to(dl, pts[i]);
        eli_draw_list_path_stroke_dashed(dl, col, ELI_DRAW_NONE, thick, 3.0f, 3.0f);
    } else {
        eli_draw_list_add_polyline(dl, pts, n, col, ELI_DRAW_NONE, thick);
    }
    if (ed->head)
        eli_diagram__arrowhead(dl, pts[n - 2], pts[n - 1], head, col);
    if (ed->tail)
        eli_diagram__arrowhead(dl, pts[1], pts[0], head, col);
    if (ed->label_len <= 0)
        return;
    eli_vec2 c = eli_diagram__to_screen(v, path->label_at);
    float hw = path->label_size.x * v->scale * 0.5f + 3.0f;
    float hh = path->label_size.y * v->scale * 0.5f + 1.0f;
    eli_draw_list_add_rect_filled(dl, eli_make_vec2(c.x - hw, c.y - hh),
                                  eli_make_vec2(c.x + hw, c.y + hh),
                                  eli_get_color_u32(ELI_COL_WINDOW_BG, 1.0f), 2.0f,
                                  ELI_DRAW_ROUND_CORNERS_ALL);
    eli_diagram__text_centered(dl, v, c, src + ed->label_off, ed->label_len,
                               eli_get_color_u32(ELI_COL_TEXT, 1.0f));
}

/** Fill and outline one node's shape between screen corners a (top-left) and b. */
static inline void eli_diagram__draw_shape(eli_draw_list *dl, int shape, eli_vec2 a, eli_vec2 b,
                                           eli_col32 fill, eli_col32 line)
{
    eli_vec2 c = eli_make_vec2((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
    float h = b.y - a.y;
    if (shape == ELI_DIAGRAM_SHAPE_DIAMOND) {
        eli_vec2 t = eli_make_vec2(c.x, a.y), r = eli_make_vec2(b.x, c.y);
        eli_vec2 bo = eli_make_vec2(c.x, b.y), l = eli_make_vec2(a.x, c.y);
        eli_draw_list_add_quad_filled(dl, t, r, bo, l, fill);
        eli_draw_list_add_quad(dl, t, r, bo, l, line, 1.0f);
    } else if (shape == ELI_DIAGRAM_SHAPE_CIRCLE) {
        eli_draw_list_add_circle_filled(dl, c, (b.x - a.x) * 0.5f, fill, 0);
        eli_draw_list_add_circle(dl, c, (b.x - a.x) * 0.5f, line, 0, 1.0f);
    } else {
        float round = shape == ELI_DIAGRAM_SHAPE_ROUND ? h * 0.25f
                      : (shape == ELI_DIAGRAM_SHAPE_STADIUM ? h * 0.5f : 0.0f);
        eli_draw_list_add_rect_filled(dl, a, b, fill, round, ELI_DRAW_ROUND_CORNERS_ALL);
        eli_draw_list_add_rect(dl, a, b, line, round, ELI_DRAW_ROUND_CORNERS_ALL, 1.0f);
        if (shape == ELI_DIAGRAM_SHAPE_SUBROUTINE) {
            float inset = h * 0.25f;
            eli_draw_list_add_line(dl, eli_make_vec2(a.x + inset, a.y),
                                   eli_make_vec2(a.x + inset, b.y), line, 1.0f);
            eli_draw_list_add_line(dl, eli_make_vec2(b.x - inset, a.y),
                                   eli_make_vec2(b.x - inset, b.y), line, 1.0f);
        }
    }
}

/**
 * Draw a laid-out flowchart.
 *
 * @param hovered  Node index under the pointer, or -1.
 *
 * Thread-safe: no  Reentrant: no
 */
static inline void eli_diagram__flow_draw(eli_draw_list *dl, const eli_diagram__view *v,
                                          const char *src, const eli_diagram__flow *f,
                                          const eli_diagram__flow_layout *l, int hovered)
{
    eli_col32 edge_col = eli_get_color_u32(ELI_COL_TEXT_DISABLED, 1.0f);
    eli_col32 edge_hot = eli_get_color_u32(ELI_COL_TEXT, 1.0f);
    for (int e = 0; e < f->edges.count; e++) {
        const eli_diagram__flow_edge *ed = &ELI_DIAGRAM__AT(f->edges, eli_diagram__flow_edge, e);
        bool hot = hovered >= 0 && (ed->from == hovered || ed->to == hovered);
        eli_diagram__draw_edge(dl, v, src, ed, &ELI_DIAGRAM__AT(l->paths, eli_diagram__lpath, e),
                               (const eli_vec2 *)l->points.data, hot ? edge_hot : edge_col);
    }
    eli_col32 fill = eli_get_color_u32(ELI_COL_FRAME_BG, 1.0f);
    eli_col32 fill_hot = eli_get_color_u32(ELI_COL_FRAME_BG_HOVERED, 1.0f);
    eli_col32 line = eli_get_color_u32(ELI_COL_BORDER, 1.0f);
    eli_col32 text = eli_get_color_u32(ELI_COL_TEXT, 1.0f);
    for (int i = 0; i < f->nodes.count; i++) {
        const eli_diagram__flow_node *n = &ELI_DIAGRAM__AT(f->nodes, eli_diagram__flow_node, i);
        const eli_diagram__lnode *ln = &ELI_DIAGRAM__AT(l->lnodes, eli_diagram__lnode, i);
        float hw = ln->w * 0.5f, hh = ln->h * 0.5f;
        eli_vec2 a = eli_diagram__to_screen(v, eli_make_vec2(ln->x - hw, ln->y - hh));
        eli_vec2 b = eli_diagram__to_screen(v, eli_make_vec2(ln->x + hw, ln->y + hh));
        a = eli_make_vec2(floorf(a.x), floorf(a.y));
        b = eli_make_vec2(floorf(b.x), floorf(b.y));
        eli_diagram__draw_shape(dl, n->shape, a, b, i == hovered ? fill_hot : fill, line);
        eli_diagram__text_centered(dl, v, eli_make_vec2((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f),
                                   src + n->text_off, n->text_len, text);
    }
}

/** The node whose box contains layout point p, or -1. */
static inline int eli_diagram__flow_node_at(const eli_diagram__flow *f,
                                            const eli_diagram__flow_layout *l, eli_vec2 p)
{
    for (int i = f->nodes.count - 1; i >= 0; i--) {
        const eli_diagram__lnode *ln = &ELI_DIAGRAM__AT(l->lnodes, eli_diagram__lnode, i);
        if (fabsf(p.x - ln->x) <= ln->w * 0.5f && fabsf(p.y - ln->y) <= ln->h * 0.5f)
            return i;
    }
    return -1;
}

#endif /* ELI_DIAGRAM_ELI_DIAGRAM_FLOWCHART_DRAW_H */
