/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_chart_scale.h
 * @brief Chart scales: linear and base-10 log mapping, nice-number domains and
 *        ticks, tick label formatting, and the float range / y-mapping helpers
 *        that eli_plot uses (one value mapping for both widgets).
 *
 * Log ticks use whole exponents and an exact power-of-ten table, never a
 * log10/pow round trip: the log is computed as log(x)/ln 10, which can land
 * at 2.9999 for 1000.
 *
 * @status Chart core.
 * @issues None
 * @todo None
 */
#ifndef ELI_CHART_ELI_CHART_SCALE_H
#define ELI_CHART_ELI_CHART_SCALE_H

#include "eli_chart_types.h"

#include "../core/eli_platform.h"

#include <stdio.h>

/* ---------------------------------------------------------------------------
 * Float helpers shared with eli_plot (moved here from eli_plot.h)
 * --------------------------------------------------------------------------- */

/**
 * Walk values_count samples through a float getter and return their [min, max].
 * Falls back to [0, 1] when values_count is zero.
 *
 * @param getter        Sample accessor.
 * @param data          User data passed to each getter call.
 * @param values_count  Number of samples.
 * @param values_offset Circular start index.
 * @param out_min       Receives the minimum sample value.
 * @param out_max       Receives the maximum sample value.
 *
 * Thread-safe: no  Reentrant: yes
 */
static inline void eli_chart_scale_find_range_f(float (*getter)(void *, int), void *data,
                                                int values_count, int values_offset,
                                                float *out_min, float *out_max)
{
    if (values_count <= 0) {
        *out_min = 0.0f;
        *out_max = 1.0f;
        return;
    }
    float mn = FLT_MAX;
    float mx = -FLT_MAX;
    for (int i = 0; i < values_count; i++) {
        float v = getter(data, (values_offset + i) % values_count);
        if (v < mn) mn = v;
        if (v > mx) mx = v;
    }
    *out_min = (mn == FLT_MAX) ? 0.0f : mn;
    *out_max = (mx == -FLT_MAX) ? 1.0f : mx;
}

/**
 * Map a value to a screen y inside [max_y - h, max_y], clamped: scale_min maps to
 * the bottom (max_y), scale_min + scale_range to the top. scale_range must be > 0.
 *
 * Thread-safe: yes  Reentrant: yes
 */
static inline float eli_chart_scale_value_to_y_f(float v, float scale_min, float scale_range,
                                                 float max_y, float h)
{
    float norm = eli_clamp_f((v - scale_min) / scale_range, 0.0f, 1.0f);
    return max_y - norm * h;
}

/* ---------------------------------------------------------------------------
 * Powers of ten
 * --------------------------------------------------------------------------- */

/**
 * Base-10 log through log(), which the wasm build maps to the platform's own
 * double log (JAClibc's log10 needs long-double builtins wasm32 lacks).
 */
static inline double eli_chart_scale_log10(double v)
{
    return log(v) / 2.30258509299404568402;
}

/** 10^e exactly as the nearest double for |e| <= 22, else pow(). */
static inline double eli_chart_scale_pow10(int e)
{
    static const double table[45] = {
        1e-22, 1e-21, 1e-20, 1e-19, 1e-18, 1e-17, 1e-16, 1e-15, 1e-14, 1e-13, 1e-12,
        1e-11, 1e-10, 1e-9,  1e-8,  1e-7,  1e-6,  1e-5,  1e-4,  1e-3,  1e-2,  1e-1,
        1e0,   1e1,   1e2,   1e3,   1e4,   1e5,   1e6,   1e7,   1e8,   1e9,   1e10,
        1e11,  1e12,  1e13,  1e14,  1e15,  1e16,  1e17,  1e18,  1e19,  1e20,  1e21, 1e22
    };
    if (e >= -22 && e <= 22)
        return table[e + 22];
    return pow(10.0, (double)e);
}

/** Largest e with 10^e <= v, for finite v > 0 (corrects log10 rounding). */
static inline int eli_chart_scale_floor_log10(double v)
{
    int e = (int)floor(eli_chart_scale_log10(v));
    if (eli_chart_scale_pow10(e) > v)
        e--;
    else if (eli_chart_scale_pow10(e + 1) <= v)
        e++;
    return e;
}

/* ---------------------------------------------------------------------------
 * Linear domains and ticks
 * --------------------------------------------------------------------------- */

/**
 * The "nice" step (1, 2 or 5 x 10^e) that splits range into about target parts.
 *
 * @param range     Domain length (> 0).
 * @param target    Wanted number of intervals (>= 1).
 * @param out_exp   Receives e.
 * @return          The step.
 *
 * Thread-safe: yes  Reentrant: yes
 */
static inline double eli_chart_scale_nice_step(double range, int target, int *out_exp)
{
    double raw = range / (double)(target < 1 ? 1 : target);
    int e = eli_chart_scale_floor_log10(raw);
    double base = eli_chart_scale_pow10(e);
    double m = raw / base;
    double nice = (m <= 1.0) ? 1.0 : (m <= 2.0) ? 2.0 : (m <= 5.0) ? 5.0 : 10.0;
    if (nice == 10.0) {
        nice = 1.0;
        e++;
        base = eli_chart_scale_pow10(e);
    }
    *out_exp = e;
    return nice * base;
}

/**
 * Widen [lo, hi] by a 5% margin on each side so data never touches the plot
 * edge; ticks then fall inside. With include_zero the domain reaches 0 and a
 * side at 0 gets no margin (bars start on the edge). A degenerate domain
 * widens by +/-0.5 first.
 *
 * Thread-safe: yes  Reentrant: yes
 */
static inline void eli_chart_scale_fit_linear(double lo, double hi, bool include_zero,
                                              double *out_lo, double *out_hi)
{
    if (include_zero) {
        if (lo > 0.0) lo = 0.0;
        if (hi < 0.0) hi = 0.0;
    }
    if (!(hi > lo)) {
        lo -= 0.5;
        hi += 0.5;
    }
    double margin = (hi - lo) * 0.05;
    *out_lo = (include_zero && lo == 0.0) ? lo : lo - margin;
    *out_hi = (include_zero && hi == 0.0) ? hi : hi + margin;
}

/**
 * Fill ticks with the multiples of the nice step inside [lo, hi], all major.
 *
 * Thread-safe: yes  Reentrant: yes
 */
static inline void eli_chart_scale_ticks_linear(double lo, double hi, int target,
                                                eli_chart_ticks *ticks)
{
    ticks->count = 0;
    ticks->decimals = 0;
    if (!(hi > lo))
        return;
    int e = 0;
    double step = eli_chart_scale_nice_step(hi - lo, target, &e);
    double first = ceil(lo / step - 1e-9);
    ticks->decimals = (e < 0) ? -e : 0;
    if (e < -6 || e > 6)
        ticks->decimals = -1;
    for (double k = first; ticks->count < ELI_CHART_MAX_TICKS; k += 1.0) {
        double v = k * step;
        if (v > hi + step * 1e-9)
            break;
        if (fabs(v) < step * 1e-9)
            v = 0.0;
        ticks->value[ticks->count] = v;
        ticks->major[ticks->count] = true;
        ticks->count++;
    }
}

/* ---------------------------------------------------------------------------
 * Log domains and ticks
 * --------------------------------------------------------------------------- */

/**
 * Pad a positive [lo, hi] by 2% of its log span on each side (at least 0.01
 * decade). Non-positive or degenerate input widens to x/÷ 10.
 *
 * Thread-safe: yes  Reentrant: yes
 */
static inline void eli_chart_scale_fit_log(double lo, double hi, double *out_lo, double *out_hi)
{
    if (!(lo > 0.0) || !(hi > 0.0)) {
        *out_lo = 1.0;
        *out_hi = 10.0;
        return;
    }
    if (!(hi > lo)) {
        *out_lo = lo / 10.0;
        *out_hi = hi * 10.0;
        return;
    }
    double l0 = eli_chart_scale_log10(lo), l1 = eli_chart_scale_log10(hi);
    double pad = eli_max_f((float)((l1 - l0) * 0.02), 0.01f);
    *out_lo = pow(10.0, l0 - pad);
    *out_hi = pow(10.0, l1 + pad);
}

/** Append one tick if there is room. */
static inline void eli_chart_scale__push_tick(eli_chart_ticks *ticks, double v, bool major)
{
    if (ticks->count >= ELI_CHART_MAX_TICKS)
        return;
    ticks->value[ticks->count] = v;
    ticks->major[ticks->count] = major;
    ticks->count++;
}

/**
 * Ticks for a log axis over positive [lo, hi]. Under one decade: linear nice
 * ticks (placed by the log map). Up to two decades: 1, 2, 5 x 10^e. More: whole
 * decades, thinned to about target labels. Minor ticks 1..9 x 10^e when the span
 * is at most three decades.
 *
 * Thread-safe: yes  Reentrant: yes
 */
static inline void eli_chart_scale_ticks_log(double lo, double hi, int target,
                                             eli_chart_ticks *ticks)
{
    ticks->count = 0;
    ticks->decimals = -1;
    if (!(lo > 0.0) || !(hi > lo))
        return;
    double span = eli_chart_scale_log10(hi) - eli_chart_scale_log10(lo);
    if (span < 1.0) {
        eli_chart_scale_ticks_linear(lo, hi, target, ticks);
        return;
    }
    int e0 = eli_chart_scale_floor_log10(lo);
    int e1 = eli_chart_scale_floor_log10(hi);
    int thin = (e1 - e0 + 1 + target - 1) / (target < 1 ? 1 : target);
    if (thin < 1) thin = 1;
    for (int e = e0; e <= e1; e++) {
        double base = eli_chart_scale_pow10(e);
        for (int m = 1; m <= 9; m++) {
            double v = base * (double)m;
            if (v < lo || v > hi)
                continue;
            bool major = (m == 1 && (e - e0) % thin == 0) || (span <= 2.0 && (m == 2 || m == 5));
            if (major || span <= 3.0)
                eli_chart_scale__push_tick(ticks, v, major);
        }
    }
}

/* ---------------------------------------------------------------------------
 * Mapping and labels
 * --------------------------------------------------------------------------- */

/**
 * Position of v in [lo, hi] as a fraction (0 = lo, 1 = hi; not clamped). On a
 * log axis a non-positive v returns NaN, which callers treat as a gap.
 *
 * Thread-safe: yes  Reentrant: yes
 */
static inline double eli_chart_scale_to_unit(double v, double lo, double hi, bool log_axis)
{
    if (log_axis) {
        if (!(v > 0.0))
            return NAN;
        return (eli_chart_scale_log10(v) - eli_chart_scale_log10(lo)) /
               (eli_chart_scale_log10(hi) - eli_chart_scale_log10(lo));
    }
    return (v - lo) / (hi - lo);
}

/** Write v with an SI suffix (k, M, G, T) and at most 3 significant digits. */
static inline void eli_chart_scale__format_si(double v, char *buf, size_t size)
{
    static const char suffix[] = { 'k', 'M', 'G', 'T' };
    double a = fabs(v);
    int s = (a >= 1e12) ? 3 : (a >= 1e9) ? 2 : (a >= 1e6) ? 1 : 0;
    snprintf(buf, size, "%.3g%c", v / eli_chart_scale_pow10(3 * (s + 1)), suffix[s]);
}

/**
 * Format a tick value. Linear ticks use the axis' fixed decimals; log ticks that
 * are outside 1e-3..1e4 print as 1e4 / 1e-6.
 *
 * @param v         Tick value.
 * @param ticks     The axis ticks (for decimals).
 * @param flags     The axis flags (LOG, SI).
 * @param buf       Output buffer.
 * @param size      Its size.
 *
 * Thread-safe: yes  Reentrant: yes
 */
static inline void eli_chart_scale_format_tick(double v, const eli_chart_ticks *ticks,
                                               eli_chart_axis_flags flags, char *buf, size_t size)
{
    double a = fabs(v);
    if ((flags & ELI_CHART_AXIS_SI) && a >= 1e4) {
        eli_chart_scale__format_si(v, buf, size);
        return;
    }
    if ((flags & ELI_CHART_AXIS_LOG) && a > 0.0 && (a < 1e-3 || a >= 1e4)) {
        int e = eli_chart_scale_floor_log10(a);
        double m = v / eli_chart_scale_pow10(e);
        if (fabs(m - 1.0) < 1e-9)
            snprintf(buf, size, "1e%d", e);
        else
            snprintf(buf, size, "%.0fe%d", m, e);
        return;
    }
    if (ticks->decimals >= 0)
        snprintf(buf, size, "%.*f", ticks->decimals, v);
    else
        snprintf(buf, size, "%.4g", v);
}

#endif /* ELI_CHART_ELI_CHART_SCALE_H */
