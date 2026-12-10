/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_chart_types.h
 * @brief Public chart types: chart, axis and series flags, the line style, the
 *        delta mode, and the info / hover readouts an app or test reads back
 *        after eli_chart_end.
 *
 * @status Chart core.
 * @issues None
 * @todo None
 */
#ifndef ELI_CHART_ELI_CHART_TYPES_H
#define ELI_CHART_ELI_CHART_TYPES_H

#include "../core/eli_platform.h"
#include "../core/eli_types.h"

/* ---------------------------------------------------------------------------
 * Limits
 * --------------------------------------------------------------------------- */

/** Series per chart; more are ignored and counted in eli_chart_info.dropped_series. */
#ifndef ELI_CHART_MAX_SERIES
#define ELI_CHART_MAX_SERIES 32
#endif

/** Ticks per axis (major and minor together). */
#define ELI_CHART_MAX_TICKS 40

/** Categories per chart (eli_chart_set_categories); more are ignored. */
#define ELI_CHART_MAX_CATEGORIES 256

/* ---------------------------------------------------------------------------
 * Flags
 * --------------------------------------------------------------------------- */

/** Whole-chart flags for eli_chart_begin. */
typedef int eli_chart_flags;
enum eli_chart_flags_ {
    ELI_CHART_NONE           = 0,
    ELI_CHART_NO_LEGEND      = 1 << 0,  /* no legend box                          */
    ELI_CHART_NO_TOOLTIP     = 1 << 1,  /* hover highlight only, no tooltip window */
    ELI_CHART_NO_GRID        = 1 << 2,  /* no grid lines                          */
    ELI_CHART_NO_FRAME       = 1 << 3,  /* no frame background                    */
    ELI_CHART_LEGEND_OUTSIDE = 1 << 4,  /* legend right of the plot, not inside   */
    ELI_CHART_HORIZONTAL     = 1 << 5   /* bars / boxes: categories on the y axis */
};

/** Per-axis flags for eli_chart_axes. */
typedef int eli_chart_axis_flags;
enum eli_chart_axis_flags_ {
    ELI_CHART_AXIS_NONE         = 0,
    ELI_CHART_AXIS_LOG          = 1 << 0,  /* base-10 log scale; non-positive values skipped */
    ELI_CHART_AXIS_INVERT       = 1 << 1,  /* high values left / at the bottom               */
    ELI_CHART_AXIS_NO_TICKS     = 1 << 2,  /* no tick labels or grid on this axis            */
    ELI_CHART_AXIS_INCLUDE_ZERO = 1 << 3,  /* the auto domain always reaches 0 (linear)      */
    ELI_CHART_AXIS_SI           = 1 << 4   /* tick labels >= 10^4 as 12k, 3.4M, 1G           */
};

/** Per-series flags, in eli_chart_line_style.flags. */
typedef int eli_chart_series_flags;
enum eli_chart_series_flags_ {
    ELI_CHART_SERIES_NONE      = 0,
    ELI_CHART_SERIES_BASELINE  = 1 << 0,  /* neutral ink (ELI_COL_CHART_BASELINE), 2 px */
    ELI_CHART_SERIES_DASHED    = 1 << 1,  /* dashed stroke                              */
    ELI_CHART_SERIES_MARKERS   = 1 << 2,  /* a square marker on every drawn point       */
    ELI_CHART_SERIES_NO_LEGEND = 1 << 3,  /* not listed in the legend                   */
    ELI_CHART_SERIES_STRIP     = 1 << 4   /* eli_chart_box: every sample as a point     */
};

/** How eli_chart_line_delta compares a series with its reference. */
typedef enum {
    ELI_CHART_DELTA_DIFF  = 0,  /* y - ref(x)  */
    ELI_CHART_DELTA_RATIO = 1   /* y / ref(x)  */
} eli_chart_delta_mode;

/**
 * Look of one line series. Pass NULL for the defaults (palette colour in series
 * order, 1.5 px, solid). A zero colour or thickness also means the default.
 */
typedef struct eli_chart_line_style {
    eli_chart_series_flags flags;
    eli_col32 color;
    float thickness;
} eli_chart_line_style;

/* ---------------------------------------------------------------------------
 * Readouts
 * --------------------------------------------------------------------------- */

/** The ticks of one axis, in increasing value order. */
typedef struct eli_chart_ticks {
    double value[ELI_CHART_MAX_TICKS];
    bool major[ELI_CHART_MAX_TICKS];  /* labelled ticks; minor ticks get a grid line only */
    int count;
    int decimals;                     /* fixed decimals used by linear labels, -1 = %g */
} eli_chart_ticks;

/** Geometry and scales of the last chart, valid after eli_chart_end. */
typedef struct eli_chart_info {
    eli_rect frame;                   /* the whole item                       */
    eli_rect plot;                    /* the data area inside the axes        */
    eli_rect legend;                  /* the legend box (zero size when none) */
    double x_min, x_max;              /* fitted or set x domain               */
    double y_min, y_max;              /* fitted or set y domain               */
    eli_chart_axis_flags x_flags, y_flags;
    eli_chart_ticks x_ticks, y_ticks;
    int category_count;               /* categories set (capped)              */
    int series_count;                 /* recorded series (capped)             */
    int dropped_series;               /* series past ELI_CHART_MAX_SERIES     */
    int drawn_points[ELI_CHART_MAX_SERIES]; /* points emitted per series, after decimation */
    bool hidden[ELI_CHART_MAX_SERIES];      /* hidden from the legend this frame          */
} eli_chart_info;

/**
 * One series' value at the hovered x (or category). For a bar, lo / hi are its
 * error bounds; for a box, y is the median, lo / hi the quartiles and n the
 * sample count.
 */
typedef struct eli_chart_hover_item {
    int series;                       /* index in record order                */
    const char *label;                /* the caller's label (borrowed)        */
    int index;                        /* sample index, or category for bars / boxes */
    double x, y;
    double lo, hi;                    /* band / error / quartile bounds when has_band */
    bool has_band;
    int n;                            /* box: samples in the category           */
} eli_chart_hover_item;

/** What the pointer is over, valid after eli_chart_end until the next begin. */
typedef struct eli_chart_hover {
    bool valid;                       /* false when the pointer is outside the plot */
    double x;                         /* x of the hovered sample (first series)     */
    int category;                     /* hovered category, -1 when none             */
    int row, col;                     /* hovered heatmap cell, -1 when none         */
    int count;
    eli_chart_hover_item items[ELI_CHART_MAX_SERIES];
} eli_chart_hover;

#endif /* ELI_CHART_ELI_CHART_TYPES_H */
