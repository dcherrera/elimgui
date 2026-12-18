/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_chart_palette.h
 * @brief Chart colours: series colours from the ELI_COL_CHART_SERIES_* slots in
 *        series order, the translucent fill used by bands and boxes, and the
 *        heatmap colour maps (sequential and diverging, 9 stops each).
 *
 * @status Chart core.
 * @issues None
 * @todo None
 */
#ifndef ELI_CHART_ELI_CHART_PALETTE_H
#define ELI_CHART_ELI_CHART_PALETTE_H

#include "../core/eli_platform.h"
#include "../style/eli_style_color_utils.h"

/** Number of series colour slots (ELI_COL_CHART_SERIES_0..7). */
#define ELI_CHART_PALETTE_SIZE 8

/** Alpha multiplier for band and box fills. */
#define ELI_CHART_FILL_ALPHA 0.22f

/**
 * The themed colour of series slot `index` (cycles every 8), with style alpha.
 *
 * Thread-safe: no  Reentrant: yes
 */
static inline eli_col32 eli_chart_series_color(int index)
{
    int slot = index % ELI_CHART_PALETTE_SIZE;
    if (slot < 0)
        slot += ELI_CHART_PALETTE_SIZE;
    return eli_get_color_u32(ELI_COL_CHART_SERIES_0 + slot, 1.0f);
}

/** The translucent fill of a series colour (bands, boxes). */
static inline eli_col32 eli_chart_fill_color(eli_col32 col)
{
    uint32_t a = (col & ELI_COL32_A_MASK) >> ELI_COL32_A_SHIFT;
    a = (uint32_t)((float)a * ELI_CHART_FILL_ALPHA + 0.5f);
    return (col & ~ELI_COL32_A_MASK) | (a << ELI_COL32_A_SHIFT);
}

/** Heatmap colour maps. */
typedef enum {
    ELI_CHART_MAP_SEQUENTIAL = 0,  /* dark violet -> blue -> green -> yellow (viridis stops) */
    ELI_CHART_MAP_DIVERGING  = 1   /* blue -> near-white -> red, centred on a value          */
} eli_chart_colormap;

/** Number of stops per colour map. */
#define ELI_CHART_MAP_STOPS 9

/** The stops of a map as packed RGB (0xRRGGBB), low to high. */
static inline const uint32_t *eli_chart__map_stops(eli_chart_colormap map)
{
    static const uint32_t sequential[ELI_CHART_MAP_STOPS] = {
        0x440154, 0x472D7B, 0x3B528B, 0x2C728E, 0x21918C, 0x28AE80, 0x5EC962, 0xADDC30, 0xFDE725
    };
    static const uint32_t diverging[ELI_CHART_MAP_STOPS] = {
        0x2166AC, 0x4393C3, 0x92C5DE, 0xD1E5F0, 0xF7F7F7, 0xFDDBC7, 0xF4A582, 0xD6604D, 0xB2182B
    };
    return map == ELI_CHART_MAP_DIVERGING ? diverging : sequential;
}

/** One 8-bit channel at `shift`, f/256 of the way from a to b. */
static inline int eli_chart__lerp_channel(uint32_t a, uint32_t b, int shift, int f)
{
    int ca = (int)((a >> shift) & 255u), cb = (int)((b >> shift) & 255u);
    return ca + (((cb - ca) * f) >> 8);
}

/**
 * The map's colour at t in [0, 1] (clamped), linear between stops per channel
 * in integer steps of 1/256, fully opaque. Deterministic on every platform.
 *
 * Thread-safe: yes  Reentrant: yes
 */
static inline eli_col32 eli_chart_colormap_sample(eli_chart_colormap map, float t)
{
    const uint32_t *stops = eli_chart__map_stops(map);
    if (!(t > 0.0f)) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    int pos = (int)(t * (float)((ELI_CHART_MAP_STOPS - 1) * 256) + 0.5f);
    int i = pos >> 8, f = pos & 255;
    if (i >= ELI_CHART_MAP_STOPS - 1) {
        i = ELI_CHART_MAP_STOPS - 2;
        f = 256;
    }
    uint32_t a = stops[i], b = stops[i + 1];
    return ELI_COL32(eli_chart__lerp_channel(a, b, 16, f), eli_chart__lerp_channel(a, b, 8, f),
                     eli_chart__lerp_channel(a, b, 0, f), 255);
}

/** Black or white, whichever reads better on a background colour. */
static inline eli_col32 eli_chart_contrast_text(eli_col32 bg)
{
    uint32_t r = (bg >> ELI_COL32_R_SHIFT) & 255, g = (bg >> ELI_COL32_G_SHIFT) & 255;
    uint32_t b = (bg >> ELI_COL32_B_SHIFT) & 255;
    return (r * 299 + g * 587 + b * 114) > 140000u ? ELI_COL32(0, 0, 0, 255)
                                                    : ELI_COL32(255, 255, 255, 255);
}

#endif /* ELI_CHART_ELI_CHART_PALETTE_H */
