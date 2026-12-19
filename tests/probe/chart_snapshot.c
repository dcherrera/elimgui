/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file chart_snapshot.c
 * @brief Render a gallery of charts headlessly and rasterise the draw data to a
 *        PPM image with a tiny software rasteriser (flat triangles, atlas
 *        sampling, alpha blend, scissor), so chart output can be looked at
 *        without a window. Run through tests/probe/chart_snapshot.sh.
 *
 * Usage: chart_snapshot <out.ppm> [dark|light]
 *
 * @status Probe for the chart widgets.
 * @issues None
 * @todo None
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <eli/elimgui.h>

#define W 920
#define H 1370

static unsigned char g_fb[W * H * 3];
static unsigned char *g_tex = NULL;
static int g_tex_w = 0, g_tex_h = 0;

/** Blend one pixel. */
static void plot_px(int x, int y, float r, float g, float b, float a)
{
    unsigned char *p = &g_fb[(y * W + x) * 3];
    p[0] = (unsigned char)(p[0] + (r * 255.0f - p[0]) * a);
    p[1] = (unsigned char)(p[1] + (g * 255.0f - p[1]) * a);
    p[2] = (unsigned char)(p[2] + (b * 255.0f - p[2]) * a);
}

static float edge(float ax, float ay, float bx, float by, float px, float py)
{
    return (bx - ax) * (py - ay) - (by - ay) * (px - ax);
}

/** Fill one triangle with the first vertex colour times the atlas sample. */
static void raster_tri(const eli_draw_vert *a, const eli_draw_vert *b, const eli_draw_vert *c,
                       eli_rect clip)
{
    float area = edge(a->x, a->y, b->x, b->y, c->x, c->y);
    if (area == 0.0f)
        return;
    int x0 = (int)floorf(fminf(a->x, fminf(b->x, c->x))), x1 = (int)ceilf(fmaxf(a->x, fmaxf(b->x, c->x)));
    int y0 = (int)floorf(fminf(a->y, fminf(b->y, c->y))), y1 = (int)ceilf(fmaxf(a->y, fmaxf(b->y, c->y)));
    x0 = x0 < (int)clip.x ? (int)clip.x : x0;
    y0 = y0 < (int)clip.y ? (int)clip.y : y0;
    x1 = x1 > (int)(clip.x + clip.w) ? (int)(clip.x + clip.w) : x1;
    y1 = y1 > (int)(clip.y + clip.h) ? (int)(clip.y + clip.h) : y1;
    x0 = x0 < 0 ? 0 : x0; y0 = y0 < 0 ? 0 : y0;
    x1 = x1 > W ? W : x1; y1 = y1 > H ? H : y1;
    eli_vec4 col = eli_color_convert_u32_to_float4(a->col);
    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            float px = (float)x + 0.5f, py = (float)y + 0.5f;
            float w0 = edge(b->x, b->y, c->x, c->y, px, py) / area;
            float w1 = edge(c->x, c->y, a->x, a->y, px, py) / area;
            float w2 = 1.0f - w0 - w1;
            if (w0 < 0 || w1 < 0 || w2 < 0)
                continue;
            float u = w0 * a->u + w1 * b->u + w2 * c->u, v = w0 * a->v + w1 * b->v + w2 * c->v;
            int tx = (int)(u * (float)g_tex_w), ty = (int)(v * (float)g_tex_h);
            tx = tx < 0 ? 0 : (tx >= g_tex_w ? g_tex_w - 1 : tx);
            ty = ty < 0 ? 0 : (ty >= g_tex_h ? g_tex_h - 1 : ty);
            float ta = g_tex[(ty * g_tex_w + tx) * 4 + 3] / 255.0f;
            plot_px(x, y, col.x, col.y, col.z, col.w * ta);
        }
    }
}

static void raster_draw_data(const eli_draw_data *dd)
{
    for (int l = 0; l < dd->cmd_lists_count; l++) {
        const eli_draw_list *dl = dd->cmd_lists[l];
        for (uint32_t c = 0; c < dl->cmd_count; c++) {
            const eli_draw_cmd *cmd = &dl->cmds[c];
            for (uint32_t i = 0; i + 2 < cmd->elem_count; i += 3) {
                uint32_t k = cmd->idx_offset + i;
                raster_tri(&dl->vtx[dl->idx[k]], &dl->vtx[dl->idx[k + 1]],
                           &dl->vtx[dl->idx[k + 2]], cmd->clip_rect);
            }
        }
    }
}

/* ---------------------------------------------------------------------------
 * Gallery
 * --------------------------------------------------------------------------- */

static double g_steps[40], g_base[40], g_arm[40], g_lo[40], g_hi[40], g_big[3000], g_bigx[3000];

static void make_data(void)
{
    for (int i = 0; i < 40; i++) {
        double t = (double)i / 39.0;
        g_steps[i] = 25.0 * i;
        g_base[i] = 2.6 + 0.6 * exp(-4.0 * t);
        g_arm[i] = 2.55 + 0.62 * exp(-4.6 * t) + 0.01 * sin(i * 1.3);
        g_lo[i] = g_arm[i] - 0.02 - 0.03 * (1.0 - t);
        g_hi[i] = g_arm[i] + 0.02 + 0.03 * (1.0 - t);
    }
    for (int i = 0; i < 3000; i++) {
        g_bigx[i] = i;
        g_big[i] = 100.0 * exp(-i / 600.0) * (1.0 + 0.3 * sin(i * 0.9)) + 0.05;
    }
}

static void gallery(void)
{
    eli_set_next_window_pos(eli_make_vec2(0, 0), 0, eli_make_vec2(0, 0));
    eli_set_next_window_size(eli_make_vec2(W, H), 0);
    eli_begin("Gallery", NULL, ELI_WINDOW_NO_DECORATION | ELI_WINDOW_NO_SAVED_SETTINGS);
    eli_chart_line_style base = { ELI_CHART_SERIES_BASELINE, 0, 0.0f };
    if (eli_chart_begin("##lines", eli_make_vec2(440, 320), 0)) {
        eli_chart_axes("step", "val_bpb", 0, 0);
        eli_chart_line("bl_b0", g_steps, g_base, 40, &base);
        eli_chart_line_band("L3", g_steps, g_arm, g_lo, g_hi, 40, NULL);
        eli_chart_hline(2.7, "target 2.7");
        eli_chart_end();
    }
    eli_same_line(0, -1);
    if (eli_chart_begin("##delta", eli_make_vec2(440, 320), 0)) {
        eli_chart_axes("step", "L3 / bl_b0", 0, 0);
        eli_chart_line_delta("ratio", g_steps, g_arm, 40, g_steps, g_base, 40,
                             ELI_CHART_DELTA_RATIO, NULL);
        eli_chart_hline(1.0, NULL);
        eli_chart_end();
    }
    if (eli_chart_begin("##log", eli_make_vec2(440, 320), ELI_CHART_LEGEND_OUTSIDE)) {
        eli_chart_axes("step", "loss (log)", 0, ELI_CHART_AXIS_LOG);
        eli_chart_line("3000 pts", g_bigx, g_big, 3000, NULL);
        eli_chart_end();
    }
    eli_same_line(0, -1);
    if (eli_chart_begin("##markers", eli_make_vec2(440, 320), 0)) {
        eli_chart_axes("x", NULL, 0, ELI_CHART_AXIS_INCLUDE_ZERO);
        eli_chart_line("dashed", NULL, g_base, 12,
                       &(eli_chart_line_style){ ELI_CHART_SERIES_DASHED, 0, 0.0f });
        eli_chart_line("markers", NULL, g_arm, 12,
                       &(eli_chart_line_style){ ELI_CHART_SERIES_MARKERS, 0, 0.0f });
        eli_chart_end();
    }
    static const char *const arms[4] = { "bl_b0", "L1", "L2", "L3" };
    static const double final_a[4] = { 2.65, 2.61, 2.58, 2.63 };
    static const double lo_a[4] = { 2.63, 2.58, 2.55, 2.59 };
    static const double hi_a[4] = { 2.67, 2.63, 2.60, 2.68 };
    static const double final_b[4] = { 2.66, 2.60, 2.62, 2.60 };
    static const double seeds[24] = { 2.64, 2.65, 2.66, 2.63, 2.67, 2.65,
                                      2.60, 2.61, 2.62, 2.58, 2.63, 2.61,
                                      2.56, 2.57, 2.58, 2.55, 2.60, 2.70,
                                      2.62, 2.63, 2.59, 2.64, 2.68, 2.61 };
    static const int counts[4] = { 6, 6, 6, 6 };
    if (eli_chart_begin("##bars", eli_make_vec2(440, 320), 0)) {
        eli_chart_axes(NULL, "final val_bpb", 0, 0);
        eli_chart_set_categories(arms, 4);
        eli_chart_bars("lr 8e-3", final_a, lo_a, hi_a, 4, NULL);
        eli_chart_bars("lr 4e-3", final_b, NULL, NULL, 4, NULL);
        eli_chart_end();
    }
    eli_same_line(0, -1);
    if (eli_chart_begin("##box", eli_make_vec2(440, 320), ELI_CHART_HORIZONTAL)) {
        eli_chart_axes("val_bpb", NULL, 0, 0);
        eli_chart_set_categories(arms, 4);
        eli_chart_box("seeds", seeds, counts, 4, NULL);
        eli_chart_box("strip", seeds, counts, 4,
                      &(eli_chart_line_style){ ELI_CHART_SERIES_STRIP, 0, 0.0f });
        eli_chart_end();
    }
    static const double tok_s[6] = { 12.0, 18.5, 21.0, 24.0, 9.5, 15.0 };
    static const double quality[6] = { 2.61, 2.66, 2.70, 2.78, 2.58, 2.63 };
    static const float sizes[6] = { 8, 6, 6, 5, 12, 7 };
    static const char *const names[6] = { "Q8", "Q6", "Q5", "Q4", "BF16", "Q8+mtp" };
    if (eli_chart_begin("##scatter", eli_make_vec2(440, 320), 0)) {
        eli_chart_axes("tok/s", "val_bpb", 0, 0);
        eli_chart_scatter_ex("quants", tok_s, quality, sizes, names, 6, NULL);
        eli_chart_end();
    }
    eli_same_line(0, -1);
    static const char *const lrs[5] = { "1e-3", "2e-3", "4e-3", "8e-3", "16e-3" };
    static const char *const batches[4] = { "16", "32", "64", "128" };
    static const double grid[20] = { 1.02, 0.99, 0.97, 0.98, 1.04,
                                     1.00, 0.97, 0.95, 0.96, 1.03,
                                     0.99, 0.96, 0.94, NAN, 1.01,
                                     1.01, 0.98, 0.96, 0.97, 1.06 };
    if (eli_chart_begin("##heat", eli_make_vec2(440, 320), 0)) {
        eli_chart_axes("lr", "batch", 0, 0);
        eli_chart_heatmap("ratio", grid, 4, 5, batches, lrs, ELI_CHART_MAP_DIVERGING, 1.0);
        eli_chart_end();
    }
    eli_end();
}

static void diagrams(void)
{
    static const char *const flow =
        "graph TD\n"
        "  A[Run submitted] --> B{Tagged?}\n"
        "  B -->|yes| C[Scheduler] --> D((Node))\n"
        "  B -- no --> E[Refused]\n"
        "  D -.-> F([Ingest]) ==> G[[Assay store]]\n"
        "  G --> H(Research view)\n"
        "  F --> C\n";
    static const char *const lr =
        "flowchart LR\n  a[Mac] <--> b[bank-1] & c[bank-2]\n  b --> d[(G5)]\n";
    static const char *const bad =
        "graph TD\n  A --> \n  B -> C\n  subgraph x\n";
    eli_set_next_window_pos(eli_make_vec2(0, 0), 0, eli_make_vec2(0, 0));
    eli_set_next_window_size(eli_make_vec2(W, H), 0);
    eli_begin("Diagrams", NULL, ELI_WINDOW_NO_DECORATION | ELI_WINDOW_NO_SAVED_SETTINGS);
    eli_diagram("##flow", flow, eli_make_vec2(0, 0));
    eli_diagram("##lr", lr, eli_make_vec2(0, 0));
    eli_diagram("##bad", bad, eli_make_vec2(0, 0));
    eli_diagram("##xy", "xychart-beta\n  title \"Final val_bpb by arm\"\n"
                        "  x-axis [bl_b0, L1, L2, L3]\n  y-axis \"val_bpb\" 2.4 --> 3.0\n"
                        "  bar [2.65, 2.61, 2.58, 2.63]\n  line [2.66, 2.60, 2.62, 2.60]\n",
                eli_make_vec2(440, 240));
    eli_diagram("##tl", "timeline\n  title Assay rollout\n  section Build\n"
                        "    12-03 : store : writer\n    12-05 : mirror\n  section Use\n"
                        "    12-08 : Research view : charts\n         : picker\n    12-12 : diagrams\n",
                eli_make_vec2(0, 0));
    eli_diagram("##gantt", "gantt\n  title Charts plan\n  dateFormat YYYY-MM-DD\n"
                           "  section Charts\n    Core + line :done, p1, 2026-12-10, 1d\n"
                           "    Bars + box  :done, p2, after p1, 1d\n"
                           "    Scatter + heat :active, p3, after p2, 2d\n"
                           "  section Diagrams\n    Flowchart :crit, p4, after p3, 3d\n"
                           "    XY chart :p5, after p4, 1d\n    Release :milestone, after p5, 0d\n",
                eli_make_vec2(880, 0));
    eli_end();
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: chart_snapshot <out.ppm> [dark|light][-diagrams] [mx my]\n");
        return 2;
    }
    bool light = argc > 2 && strstr(argv[2], "light") != NULL;
    eli_context *ctx = eli_create_context();
    ctx->io.display_size = eli_make_vec2(W, H);
    if (light) eli_style_colors_light(NULL); else eli_style_colors_dark(NULL);
    eli_font_atlas *atlas = eli_font_atlas_create();
    eli_font *f = eli_font_atlas_add_font_default(atlas, NULL);
    eli_font_atlas_build(atlas);
    int bpp = 0;
    eli_font_atlas_get_tex_data_as_rgba32(atlas, &g_tex, &g_tex_w, &g_tex_h, &bpp);
    eli_push_font(f);
    make_data();
    if (argc > 4)
        eli_io_add_mouse_pos_event((float)atof(argv[3]), (float)atof(argv[4]));
    for (int i = 0; i < 3; i++) {
        ctx->io.delta_time = 1.0f / 60.0f;
        eli_frame_begin();
        if (argc > 2 && strstr(argv[2], "diagram"))
            diagrams();
        else
            gallery();
        eli_frame_end();
    }
    unsigned char bg = light ? 240 : 30;
    memset(g_fb, bg, sizeof(g_fb));
    raster_draw_data(eli_get_draw_data());
    FILE *out = fopen(argv[1], "wb");
    if (out == NULL)
        return 1;
    fprintf(out, "P6\n%d %d\n255\n", W, H);
    fwrite(g_fb, 1, sizeof(g_fb), out);
    fclose(out);
    eli_destroy_context(ctx);
    eli_font_atlas_destroy(atlas);
    return 0;
}
