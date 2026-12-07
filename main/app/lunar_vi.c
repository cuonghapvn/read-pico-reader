/* SPDX-License-Identifier: LicenseRef-Kiikoread-Personal-Study-1.0
 * vi profile wave 9: Vietnamese lunar calendar, see lunar_vi.h. Doubles and libm only; callers cache one result per day.
 */
#include "lunar_vi.h"
#include <math.h>
#include <stdio.h>

#define TZ 7.0
#define PI 3.14159265358979323846
#define DR (PI / 180.0)

static int jd_from_date(int dd, int mm, int yy) {
    int a = (14 - mm) / 12, y = yy + 4800 - a, m = mm + 12 * a - 3;
    return dd + (153 * m + 2) / 5 + 365 * y + y / 4 - y / 100 + y / 400 - 32045;  /* Gregorian only: years >= 1900 */
}
static double new_moon(int k) {
    double T = k / 1236.85, T2 = T * T, T3 = T2 * T;
    double jd1 = 2415020.75933 + 29.53058868 * k + 0.0001178 * T2 - 0.000000155 * T3;
    jd1 += 0.00033 * sin((166.56 + 132.87 * T - 0.009173 * T2) * DR);
    double M = 359.2242 + 29.10535608 * k - 0.0000333 * T2 - 0.00000347 * T3;
    double Mpr = 306.0253 + 385.81691806 * k + 0.0107306 * T2 + 0.00001236 * T3;
    double F = 21.2964 + 390.67050646 * k - 0.0016528 * T2 - 0.00000239 * T3;
    double c1 = (0.1734 - 0.000393 * T) * sin(M * DR) + 0.0021 * sin(2 * DR * M);
    c1 += -0.4068 * sin(Mpr * DR) + 0.0161 * sin(DR * 2 * Mpr);
    c1 -= 0.0004 * sin(DR * 3 * Mpr);
    c1 += 0.0104 * sin(DR * 2 * F) - 0.0051 * sin(DR * (M + Mpr));
    c1 += -0.0074 * sin(DR * (M - Mpr)) + 0.0004 * sin(DR * (2 * F + M));
    c1 -= 0.0004 * sin(DR * (2 * F - M)) + 0.0006 * sin(DR * (2 * F + Mpr));
    c1 += 0.0010 * sin(DR * (2 * F - Mpr)) + 0.0005 * sin(DR * (2 * Mpr + M));
    double dt = T < -11 ? 0.001 + 0.000839 * T + 0.0002261 * T2 - 0.00000845 * T3 - 0.000000081 * T * T3
                        : -0.000278 + 0.000265 * T + 0.000262 * T2;
    return jd1 + c1 - dt;
}
static int new_moon_day(int k) { return (int)floor(new_moon(k) + 0.5 + TZ / 24); }
static int sun_longitude(int jdn) {  /* 0..11: which 30-degree sector the sun is in at local midnight */
    double T = (jdn - 2451545.5 - TZ / 24) / 36525, T2 = T * T;
    double M = 357.52910 + 35999.05030 * T - 0.0001559 * T2 - 0.00000048 * T * T2;
    double L0 = 280.46645 + 36000.76983 * T + 0.0003032 * T2;
    double DL = (1.914600 - 0.004817 * T - 0.000014 * T2) * sin(DR * M) + (0.019993 - 0.000101 * T) * sin(DR * 2 * M) +
                0.000290 * sin(DR * 3 * M);
    double L = (L0 + DL) * DR;
    L -= PI * 2 * floor(L / (PI * 2));
    return (int)floor(L / PI * 6);
}
static int lunar_month11(int yy) {
    int off = jd_from_date(31, 12, yy) - 2415021;
    int k = (int)floor(off / 29.530588853);
    int nm = new_moon_day(k);
    return sun_longitude(nm) >= 9 ? new_moon_day(k - 1) : nm;
}
static int leap_month_offset(int a11) {
    int k = (int)floor((a11 - 2415021.076998695) / 29.530588853 + 0.5), last, i = 1;
    int arc = sun_longitude(new_moon_day(k + i));
    do { last = arc; i++; arc = sun_longitude(new_moon_day(k + i)); } while (arc != last && i < 14);
    return i - 1;
}
lunar_date_t lunar_vi_from_solar(int dd, int mm, int yy) {
    lunar_date_t out = {0, 0, 0, false};
    if (yy < 1900 || yy > 2199 || mm < 1 || mm > 12 || dd < 1 || dd > 31) return out;
    int day_number = jd_from_date(dd, mm, yy);
    int k = (int)floor((day_number - 2415021.076998695) / 29.530588853);
    /* the mean-lunation estimate of k can be one off (e.g. 2054-05-07): settle on the month that really holds the day */
    while (new_moon_day(k + 1) <= day_number) k++;
    while (new_moon_day(k) > day_number) k--;
    int month_start = new_moon_day(k);
    int a11 = lunar_month11(yy), b11 = a11, year;
    if (a11 >= month_start) { year = yy; a11 = lunar_month11(yy - 1); }
    else { year = yy + 1; b11 = lunar_month11(yy + 1); }
    int diff = (month_start - a11) / 29, month = diff + 11;
    out.day = day_number - month_start + 1;
    if (b11 - a11 > 365) {
        int leap = leap_month_offset(a11);
        if (diff >= leap) { month = diff + 10; if (diff == leap) out.leap = true; }
    }
    if (month > 12) month -= 12;
    if (month >= 11 && diff < 4) year -= 1;
    out.month = month; out.year = year;
    return out;
}
size_t lunar_vi_short(const lunar_date_t *d, char *out, size_t cap) {
    if (!d || !d->day || !cap) { if (cap) out[0] = 0; return 0; }
    int n = snprintf(out, cap, "%d/%d%s \xC3\x82L", d->day, d->month, d->leap ? "n" : "");
    return n < 0 ? 0 : (size_t)n < cap ? (size_t)n : cap - 1;
}
size_t lunar_vi_full(const lunar_date_t *d, char *out, size_t cap) {
    static const char *const can[10] = {"Giáp", "Ất", "Bính", "Đinh", "Mậu", "Kỷ", "Canh", "Tân", "Nhâm", "Quý"};
    static const char *const chi[12] = {"Tý", "Sửu", "Dần", "Mão", "Thìn", "Tỵ", "Ngọ", "Mùi", "Thân", "Dậu", "Tuất", "Hợi"};
    if (!d || !d->day || !cap) { if (cap) out[0] = 0; return 0; }
    int n = snprintf(out, cap, "ngày %d tháng %d%s năm %s %s", d->day, d->month, d->leap ? " nhuận" : "",
                     can[(d->year + 6) % 10], chi[(d->year + 8) % 12]);
    return n < 0 ? 0 : (size_t)n < cap ? (size_t)n : cap - 1;
}
