/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Copyright (C) 2026 David (Corey) Herrera */
/**
 * @file eli_diagram_date.h
 * @brief Civil dates as day numbers for gantt charts: YYYY-MM-DD parsing with
 *        month and leap-year checks, days since 1970-01-01 and back, using
 *        integer arithmetic only (no time.h, no time zones).
 *
 * @status Diagram gantt.
 * @issues None
 * @todo None
 */
#ifndef ELI_DIAGRAM_ELI_DIAGRAM_DATE_H
#define ELI_DIAGRAM_ELI_DIAGRAM_DATE_H

#include "../core/eli_platform.h"

/** True for a Gregorian leap year. */
static inline bool eli_diagram_date_is_leap(int y)
{
    return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
}

/** Days in month m (1..12) of year y. */
static inline int eli_diagram_date_month_days(int y, int m)
{
    static const int days[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    return (m == 2 && eli_diagram_date_is_leap(y)) ? 29 : days[m - 1];
}

/**
 * Days from 1970-01-01 to y-m-d (negative before). The era-based civil
 * calendar conversion; exact for every Gregorian date in int range.
 *
 * Thread-safe: yes  Reentrant: yes
 */
static inline int eli_diagram_date_to_days(int y, int m, int d)
{
    y -= m <= 2;
    int era = (y >= 0 ? y : y - 399) / 400;
    int yoe = y - era * 400;
    int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

/** The civil date of a day number (inverse of eli_diagram_date_to_days). */
static inline void eli_diagram_date_from_days(int z, int *y, int *m, int *d)
{
    z += 719468;
    int era = (z >= 0 ? z : z - 146096) / 146097;
    int doe = z - era * 146097;
    int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    int mp = (5 * doy + 2) / 153;
    *d = doy - (153 * mp + 2) / 5 + 1;
    *m = mp + (mp < 10 ? 3 : -9);
    *y = yoe + era * 400 + (*m <= 2);
}

/**
 * Parse exactly YYYY-MM-DD at s[0..len) into a day number.
 *
 * @return  false when the text is not a valid date (bad digits, month, or day
 *          for that month and year).
 *
 * Thread-safe: yes  Reentrant: yes
 */
static inline bool eli_diagram_date_parse(const char *s, int len, int *out_days)
{
    if (len != 10 || s[4] != '-' || s[7] != '-')
        return false;
    int v[3] = { 0, 0, 0 };
    static const int at[3] = { 0, 5, 8 }, n[3] = { 4, 2, 2 };
    for (int k = 0; k < 3; k++)
        for (int i = 0; i < n[k]; i++) {
            char c = s[at[k] + i];
            if (c < '0' || c > '9')
                return false;
            v[k] = v[k] * 10 + (c - '0');
        }
    if (v[1] < 1 || v[1] > 12 || v[2] < 1 || v[2] > eli_diagram_date_month_days(v[0], v[1]))
        return false;
    *out_days = eli_diagram_date_to_days(v[0], v[1], v[2]);
    return true;
}

/** Format a day number as YYYY-MM-DD into buf (at least 11 bytes). */
static inline void eli_diagram_date_format(int days, char *buf, size_t size)
{
    int y, m, d;
    eli_diagram_date_from_days(days, &y, &m, &d);
    snprintf(buf, size, "%04d-%02d-%02d", y, m, d);
}

#endif /* ELI_DIAGRAM_ELI_DIAGRAM_DATE_H */
