/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_chart_palette.h
 * @brief Chart colours: series colours from the ELI_COL_CHART_SERIES_* slots in
 *        series order, the baseline ink, and the translucent fill used by bands.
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

#endif /* ELI_CHART_ELI_CHART_PALETTE_H */
