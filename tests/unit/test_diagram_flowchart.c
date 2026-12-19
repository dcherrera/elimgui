/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file test_diagram_flowchart.c
 * @brief Diagram core + flowchart: every syntax form parses, errors name the
 *        right line and column, limits produce their errors, layout ranks /
 *        orders / places nodes without overlap and ends edges on node outlines,
 *        goldens (TD, LR, cycle with labels, shapes, error box), the cache
 *        (no re-parse for the same text, compaction, zero allocations on a
 *        hit), hover, and a 20,000-mutation fuzz that must never crash.
 *
 * Goldens: tests/goldens/diagram_flowchart/ (ELI_UPDATE_GOLDENS=1 rewrites).
 *
 * @status Diagram core and flowchart.
 * @issues None
 * @todo None
 */
#include "eli_test.h"
#include "eli_test_trace.h"
#include "eli_test_ui.h"

#define SUITE "diagram_flowchart"

static const char *const k_td =
    "graph TD\n"
    "  A[Run submitted] --> B{Tagged?}\n"
    "  B -->|yes| C[Scheduler] --> D((Node))\n"
    "  B -- no --> E[Refused]\n";
static const char *const k_lr = "flowchart LR\n  a[Mac] <--> b[bank-1] & c[bank-2]\n  b --> d\n";
static const char *const k_cycle =
    "graph TD\n  A --> B\n  B --> C\n  C -->|again| A\n  C -.-> D\n  A --> D\n";
static const char *const k_shapes =
    "graph LR\n  r[rect] --- o(round) === d{diamond}\n"
    "  c((circle)) -.- s([stadium]) ==> u[[sub]]\n";
static const char *const k_bad = "graph TD\n  A --> \n  B -> C\n  subgraph x\n";

/* ---------------------------------------------------------------------------
 * Parse helpers: a cache entry driven directly (a context with a font is
 * needed for layout text sizes).
 * --------------------------------------------------------------------------- */

static eli_diagram__entry g_entry;

static eli_diagram__entry *parse(const char *text)
{
    eli_diagram__entry_free(&g_entry);
    g_entry.used = true;
    g_entry.hovered = -1;
    eli_diagram__entry_set_text(&g_entry, text, (int)strlen(text));
    return &g_entry;
}

static const eli_diagram__flow_node *node(const eli_diagram__entry *e, int i)
{
    return &ELI_DIAGRAM__AT(e->flow.nodes, eli_diagram__flow_node, i);
}

static const eli_diagram__flow_edge *edge(const eli_diagram__entry *e, int i)
{
    return &ELI_DIAGRAM__AT(e->flow.edges, eli_diagram__flow_edge, i);
}

static bool text_is(const eli_diagram__entry *e, int off, int len, const char *want)
{
    return (int)strlen(want) == len && memcmp(e->text + off, want, (size_t)len) == 0;
}

static const eli_diagram_error *error_at(const eli_diagram__entry *e, int i)
{
    return &ELI_DIAGRAM__AT(e->errors, eli_diagram_error, i);
}

/* ---------------------------------------------------------------------------
 * Parsing
 * --------------------------------------------------------------------------- */

ELI_TEST(parse_shapes_and_text) {
    eli_diagram__entry *e = parse(k_shapes);
    ELI_ASSERT_EQ(e->errors.count, 0);
    ELI_ASSERT_EQ(e->flow.dir, ELI_DIAGRAM_DIR_LR);
    ELI_ASSERT_EQ(e->flow.nodes.count, 6);
    static const int shapes[6] = { ELI_DIAGRAM_SHAPE_RECT, ELI_DIAGRAM_SHAPE_ROUND,
                                   ELI_DIAGRAM_SHAPE_DIAMOND, ELI_DIAGRAM_SHAPE_CIRCLE,
                                   ELI_DIAGRAM_SHAPE_STADIUM, ELI_DIAGRAM_SHAPE_SUBROUTINE };
    for (int i = 0; i < 6; i++)
        ELI_ASSERT_EQ(node(e, i)->shape, shapes[i]);
    ELI_ASSERT_TRUE(text_is(e, node(e, 2)->text_off, node(e, 2)->text_len, "diamond"));
    ELI_ASSERT_EQ(e->flow.edges.count, 4);
    ELI_ASSERT_EQ(edge(e, 0)->style, ELI_DIAGRAM_EDGE_SOLID);
    ELI_ASSERT_FALSE(edge(e, 0)->head);
    ELI_ASSERT_EQ(edge(e, 1)->style, ELI_DIAGRAM_EDGE_THICK);
    ELI_ASSERT_EQ(edge(e, 2)->style, ELI_DIAGRAM_EDGE_DOTTED);
    ELI_ASSERT_TRUE(edge(e, 3)->head);
    ELI_ASSERT_EQ(edge(e, 3)->style, ELI_DIAGRAM_EDGE_THICK);
}

ELI_TEST(parse_labels_chains_groups_both_ends) {
    eli_diagram__entry *e = parse(k_td);
    ELI_ASSERT_EQ(e->errors.count, 0);
    ELI_ASSERT_EQ(e->flow.nodes.count, 5);
    ELI_ASSERT_EQ(e->flow.edges.count, 4);
    ELI_ASSERT_TRUE(text_is(e, edge(e, 1)->label_off, edge(e, 1)->label_len, "yes"));
    ELI_ASSERT_EQ(edge(e, 2)->from, 2);   /* chain: C --> D */
    ELI_ASSERT_EQ(edge(e, 2)->to, 3);
    ELI_ASSERT_TRUE(text_is(e, edge(e, 3)->label_off, edge(e, 3)->label_len, "no"));
    e = parse(k_lr);
    ELI_ASSERT_EQ(e->errors.count, 0);
    ELI_ASSERT_EQ(e->flow.edges.count, 3);  /* a <--> b, a <--> c, b --> d */
    ELI_ASSERT_TRUE(edge(e, 0)->tail && edge(e, 0)->head);
    ELI_ASSERT_EQ(edge(e, 1)->to, 2);
}

ELI_TEST(parse_quotes_comments_semicolons_first_shape_wins) {
    eli_diagram__entry *e = parse("graph TD\n%% a comment\nA[\"has ] and |\"] --> B; B(round) --> "
                                  "A{again}\n\n  B -. dotted label .-> C\n  A ----> C\n");
    ELI_ASSERT_EQ(e->errors.count, 0);
    ELI_ASSERT_TRUE(text_is(e, node(e, 0)->text_off, node(e, 0)->text_len, "has ] and |"));
    ELI_ASSERT_EQ(node(e, 0)->shape, ELI_DIAGRAM_SHAPE_RECT);  /* {again} ignored */
    ELI_ASSERT_EQ(e->flow.edges.count, 4);
    ELI_ASSERT_EQ(edge(e, 2)->style, ELI_DIAGRAM_EDGE_DOTTED);
    ELI_ASSERT_TRUE(text_is(e, edge(e, 2)->label_off, edge(e, 2)->label_len, "dotted label"));
    ELI_ASSERT_TRUE(edge(e, 3)->head);
}

ELI_TEST(errors_name_line_and_column) {
    eli_diagram__entry *e = parse(k_bad);
    ELI_ASSERT_EQ(e->errors.count, 3);
    ELI_ASSERT_EQ(error_at(e, 0)->line, 2);
    ELI_ASSERT_EQ(error_at(e, 0)->col, 8);
    ELI_ASSERT_STR_EQ(error_at(e, 0)->message, "expected a node id");
    ELI_ASSERT_EQ(error_at(e, 1)->line, 3);
    ELI_ASSERT_EQ(error_at(e, 1)->col, 5);
    ELI_ASSERT_EQ(error_at(e, 2)->line, 4);
    ELI_ASSERT_STR_EQ(error_at(e, 2)->message, "'subgraph' is not supported");
    e = parse("graph XY\nA");
    ELI_ASSERT_EQ(error_at(e, 0)->col, 7);
    e = parse("  pie title x\n");
    ELI_ASSERT_EQ(e->errors.count, 1);
    ELI_ASSERT_EQ(error_at(e, 0)->col, 3);
    e = parse("graph TD\n  A[unclosed --> B\n  C[closed]\n");
    ELI_ASSERT_EQ(e->errors.count, 1);             /* the scan stops at the line end */
    ELI_ASSERT_EQ(error_at(e, 0)->line, 2);
    ELI_ASSERT_STR_EQ(error_at(e, 0)->message, "missing ']'");
    e = parse("graph TD\n  A[\"open quote] --> B\n");
    ELI_ASSERT_STR_EQ(error_at(e, 0)->message, "unterminated quote");
    e = parse("\n\n%% only\n");
    ELI_ASSERT_STR_EQ(error_at(e, 0)->message, "empty diagram");
}

ELI_TEST(limits_are_errors) {
    static char big[ELI_DIAGRAM_MAX_NODES * 12 + 64];
    int n = snprintf(big, sizeof(big), "graph TD\n");
    for (int i = 0; i <= ELI_DIAGRAM_MAX_NODES; i++)
        n += snprintf(big + n, sizeof(big) - (size_t)n, "n%d\n", i);
    eli_diagram__entry *e = parse(big);
    ELI_ASSERT_EQ(e->errors.count, 1);
    ELI_ASSERT_STR_EQ(error_at(e, 0)->message, "too many nodes (limit 512)");
    static char label[400];
    snprintf(label, sizeof(label), "graph TD\nA[%0300d]\n", 0);
    e = parse(label);
    ELI_ASSERT_STR_EQ(error_at(e, 0)->message, "label longer than 256 bytes");
    static char huge[ELI_DIAGRAM_MAX_TEXT + 16];
    memset(huge, 'a', sizeof(huge) - 1);
    e = parse(huge);
    ELI_ASSERT_STR_EQ(error_at(e, 0)->message, "diagram text longer than 65536 bytes");
    ELI_ASSERT_NULL(e->text);
    eli_diagram__entry_free(&g_entry);
}

/* ---------------------------------------------------------------------------
 * Layout
 * --------------------------------------------------------------------------- */

static const eli_diagram__lnode *lnode(const eli_diagram__entry *e, int i)
{
    return &ELI_DIAGRAM__AT(e->layout.lnodes, eli_diagram__lnode, i);
}

static eli_diagram__entry *laid_out(const char *text)
{
    eli_diagram__entry *e = parse(text);
    eli_diagram__ensure_layout(e);
    return e;
}

ELI_TEST(layout_ranks_and_virtual_nodes) {
    eli_context *ctx = test_ui_setup();
    eli_diagram__entry *e = laid_out("graph TD\nA --> B --> C\nA --> C\n");
    ELI_ASSERT_TRUE(e->laid_out);
    ELI_ASSERT_EQ(lnode(e, 0)->rank, 0);
    ELI_ASSERT_EQ(lnode(e, 1)->rank, 1);
    ELI_ASSERT_EQ(lnode(e, 2)->rank, 2);
    ELI_ASSERT_EQ(e->layout.lnodes.count, 4);       /* A --> C spans 2 ranks: one bend */
    ELI_ASSERT_LT(lnode(e, 0)->y, lnode(e, 1)->y);
    ELI_ASSERT_LT(lnode(e, 1)->y, lnode(e, 2)->y);
    e = laid_out(k_cycle);
    ELI_ASSERT_TRUE(e->laid_out);                   /* the cycle is broken, not looped on */
    ELI_ASSERT_EQ(lnode(e, 3)->rank, 3);            /* D after C */
    test_ui_teardown(ctx);
    eli_diagram__entry_free(&g_entry);
}

ELI_TEST(layout_lr_flows_right_and_bt_up) {
    eli_context *ctx = test_ui_setup();
    eli_diagram__entry *e = laid_out("flowchart LR\nA --> B\n");
    ELI_ASSERT_LT(lnode(e, 0)->x, lnode(e, 1)->x);
    ELI_ASSERT_FLT_NEAR(lnode(e, 0)->y, lnode(e, 1)->y, 0.5f);
    e = laid_out("graph BT\nA --> B\n");
    ELI_ASSERT_GT(lnode(e, 0)->y, lnode(e, 1)->y);
    test_ui_teardown(ctx);
    eli_diagram__entry_free(&g_entry);
}

ELI_TEST(layout_no_overlap_edges_end_on_outlines) {
    eli_context *ctx = test_ui_setup();
    eli_diagram__entry *e = laid_out("graph TD\nA --> B & C & D & E\nB & C --> F\nD --> F\n");
    int n = e->flow.nodes.count;
    for (int i = 0; i < n; i++)
        for (int j = i + 1; j < n; j++) {
            const eli_diagram__lnode *a = lnode(e, i), *b = lnode(e, j);
            bool apart = fabsf(a->x - b->x) >= (a->w + b->w) * 0.5f ||
                         fabsf(a->y - b->y) >= (a->h + b->h) * 0.5f;
            ELI_ASSERT_TRUE(apart);
        }
    for (int k = 0; k < e->flow.edges.count; k++) {
        const eli_diagram__lpath *p = &ELI_DIAGRAM__AT(e->layout.paths, eli_diagram__lpath, k);
        eli_vec2 end = ELI_DIAGRAM__AT(e->layout.points, eli_vec2, p->first + p->count - 1);
        const eli_diagram__lnode *t = lnode(e, edge(e, k)->to);
        float dx = fabsf(end.x - t->x) - t->w * 0.5f, dy = fabsf(end.y - t->y) - t->h * 0.5f;
        ELI_ASSERT_LE(fmaxf(dx, dy), 0.01f);          /* inside or on the box ...   */
        ELI_ASSERT_GE(fmaxf(dx, dy), -0.01f);         /* ... and on its outline     */
    }
    test_ui_teardown(ctx);
    eli_diagram__entry_free(&g_entry);
}

ELI_TEST(layout_orders_to_reduce_crossings) {
    eli_context *ctx = test_ui_setup();
    /* Defined crossed: a->y, b->x, but x is defined before y; ordering uncrosses them. */
    eli_diagram__entry *e = laid_out("graph TD\nx\ny\na --> y\nb --> x\n");
    const eli_diagram__lnode *a = lnode(e, 2), *b = lnode(e, 3), *x = lnode(e, 0),
                             *y = lnode(e, 1);
    ELI_ASSERT_EQ((a->x < b->x), (y->x < x->x));
    test_ui_teardown(ctx);
    eli_diagram__entry_free(&g_entry);
}

/* ---------------------------------------------------------------------------
 * Widget: goldens, cache, hover
 * --------------------------------------------------------------------------- */

static const char *g_text = NULL;
static eli_draw_list *g_dl = NULL;
static test_trace_mark g_mark;
static bool g_drawn = false;

static void ui_diagram(void)
{
    eli_set_next_window_pos(eli_make_vec2(0, 0), 0, eli_make_vec2(0, 0));
    eli_set_next_window_size(eli_make_vec2(600, 500), 0);
    eli_begin("Diagram", NULL, ELI_WINDOW_NO_DECORATION | ELI_WINDOW_NO_MOVE |
                                   ELI_WINDOW_NO_SAVED_SETTINGS);
    g_dl = eli_get_window_draw_list();
    g_mark = test_trace_mark_now(g_dl);
    g_drawn = eli_diagram("##d", g_text, eli_make_vec2(0, 0));
    eli_end();
}

static void check_golden(const char *text, const char *name, bool want_drawn)
{
    eli_context *ctx = test_ui_setup();
    g_text = text;
    eli_io_add_mouse_pos_event(-100.0f, -100.0f);
    test_ui_frames(ui_diagram, 2);
    ELI_ASSERT_EQ(g_drawn, want_drawn);
    ELI_ASSERT_TRUE(test_trace_check(g_dl, g_mark, SUITE, name));
    test_ui_teardown(ctx);
}

ELI_TEST(golden_td) { check_golden(k_td, "td", true); }
ELI_TEST(golden_lr_both_ends_group) { check_golden(k_lr, "lr", true); }
ELI_TEST(golden_cycle_labels) { check_golden(k_cycle, "cycle", true); }
ELI_TEST(golden_shapes) { check_golden(k_shapes, "shapes", true); }
ELI_TEST(golden_error_box) { check_golden(k_bad, "error_box", false); }

ELI_TEST(errors_readable_through_the_api) {
    eli_context *ctx = test_ui_setup();
    g_text = k_bad;
    test_ui_frame(ui_diagram);
    eli_begin("Diagram", NULL, 0);
    eli_diagram_error errs[8];
    ELI_ASSERT_EQ(eli_diagram_errors("##d", errs, 8), 3);
    ELI_ASSERT_EQ(errs[2].line, 4);
    eli_end();
    test_ui_teardown(ctx);
}

ELI_TEST(hover_reports_node_id) {
    eli_context *ctx = test_ui_setup();
    g_text = k_td;
    test_ui_frames(ui_diagram, 2);
    eli_diagram__entry *e = NULL;
    for (int i = 0; i < g_eli_diagram_cache.count && e == NULL; i++)
        if (ELI_DIAGRAM__AT(g_eli_diagram_cache, eli_diagram__entry, i).used)
            e = &ELI_DIAGRAM__AT(g_eli_diagram_cache, eli_diagram__entry, i);
    ELI_ASSERT_NOT_NULL(e);
    const eli_diagram__lnode *b = lnode(e, 1);      /* the "Tagged?" diamond */
    float ox = 8.0f + ELI_DIAGRAM_MARGIN, oy = 8.0f + ELI_DIAGRAM_MARGIN;
    eli_io_add_mouse_pos_event(ox + b->x + b->w * 0.3f, oy + b->y - b->h * 0.2f);
    test_ui_frame(ui_diagram);
    eli_begin("Diagram", NULL, 0);
    char id[16];
    ELI_ASSERT_TRUE(eli_diagram_hovered_node("##d", id, sizeof(id)));
    ELI_ASSERT_STR_EQ(id, "B");
    eli_end();
    eli_io_add_mouse_pos_event(ox + b->x + b->w, oy + b->y);   /* empty space beside it */
    test_ui_frame(ui_diagram);
    eli_begin("Diagram", NULL, 0);
    ELI_ASSERT_FALSE(eli_diagram_hovered_node("##d", id, sizeof(id)));
    eli_end();
    test_ui_teardown(ctx);
}

static long g_calls = 0;

static void *count_alloc(size_t sz, void *user)
{
    (void)user;
    g_calls++;
    return malloc(sz);
}

static void count_free(void *p, void *user)
{
    (void)user;
    free(p);
}

ELI_TEST(cache_hit_allocates_nothing_and_text_change_reparses) {
    eli_set_allocator_functions(count_alloc, count_free, NULL);
    eli_context *ctx = test_ui_setup();
    const char *cases[3] = { k_cycle, k_bad, k_shapes };
    for (int k = 0; k < 3; k++) {
        g_text = cases[k];
        eli_io_add_mouse_pos_event(120.0f, 60.0f);
        test_ui_frames(ui_diagram, 50);
        long before = g_calls;
        test_ui_frames(ui_diagram, 100);
        ELI_ASSERT_EQ(g_calls - before, 0);
    }
    long before = g_calls;
    g_text = k_td;                                  /* a new text parses and lays out again */
    test_ui_frame(ui_diagram);
    ELI_ASSERT_GT(g_calls - before, 0);
    test_ui_teardown(ctx);
    eli_set_allocator_functions(NULL, NULL, NULL);
}

static void ui_nothing(void) {}

static void ui_other(void)
{
    eli_begin("Other", NULL, ELI_WINDOW_NO_SAVED_SETTINGS);
    eli_diagram("##other", "graph LR\nX --> Y\n", eli_make_vec2(0, 0));
    eli_end();
}

ELI_TEST(cache_frees_entries_not_drawn) {
    eli_context *ctx = test_ui_setup();
    ctx->io.config_memory_compact_frames = 5;
    g_text = k_td;
    test_ui_frame(ui_diagram);
    ELI_ASSERT_EQ(g_eli_diagram_cache.count, 1);
    test_ui_frames(ui_nothing, 10);
    test_ui_frame(ui_other);                        /* compaction runs on the next diagram call */
    int used = 0;
    for (int i = 0; i < g_eli_diagram_cache.count; i++)
        used += ELI_DIAGRAM__AT(g_eli_diagram_cache, eli_diagram__entry, i).used;
    ELI_ASSERT_EQ(used, 1);                         /* "##other" only; "##d" was freed */
    test_ui_teardown(ctx);
}

/* ---------------------------------------------------------------------------
 * Fuzz
 * --------------------------------------------------------------------------- */

ELI_TEST(fuzz_mutations_never_crash) {
    eli_context *ctx = test_ui_setup();
    const char *const seeds[4] = { k_td, k_lr, k_cycle, k_shapes };
    static const char alphabet[] = "[](){}<>|-.=&;%\"\n AZaz09_";
    char buf[512];
    unsigned seed = 2026u;
    int drawn = 0, errored = 0;
    for (int it = 0; it < 20000; it++) {
        const char *src = seeds[it % 4];
        int len = (int)strlen(src);
        memcpy(buf, src, (size_t)len);
        int edits = 1 + (int)((seed >> 3) % 6);
        for (int k = 0; k < edits; k++) {
            seed = seed * 1103515245u + 12345u;
            int at = (int)((seed >> 8) % (unsigned)(len > 0 ? len : 1));
            int op = (int)((seed >> 4) % 4);
            if (op == 0 && len > 0) {                 /* replace a byte */
                buf[at] = alphabet[(seed >> 16) % (sizeof(alphabet) - 1)];
            } else if (op == 1 && len < (int)sizeof(buf) - 1) {   /* insert */
                memmove(buf + at + 1, buf + at, (size_t)(len - at));
                buf[at] = alphabet[(seed >> 16) % (sizeof(alphabet) - 1)];
                len++;
            } else if (op == 2 && len > 0) {          /* delete */
                memmove(buf + at, buf + at + 1, (size_t)(len - at - 1));
                len--;
            } else {                                  /* truncate */
                len = at;
            }
        }
        eli_diagram__entry_free(&g_entry);
        g_entry.used = true;
        eli_diagram__entry_set_text(&g_entry, buf, len);
        eli_diagram__ensure_layout(&g_entry);
        if (g_entry.errors.count > 0)
            errored++;
        else if (g_entry.laid_out)
            drawn++;
        ELI_ASSERT_TRUE(g_entry.errors.count > 0 || g_entry.laid_out);
    }
    ELI_ASSERT_GT(drawn, 1000);                       /* the fuzz reaches the layout ... */
    ELI_ASSERT_GT(errored, 1000);                     /* ... and the error paths       */
    eli_diagram__entry_free(&g_entry);
    test_ui_teardown(ctx);
}

ELI_TEST_MAIN()
