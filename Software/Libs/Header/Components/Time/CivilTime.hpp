/**
 ******************************************************************************
 * @file    CivilTime.hpp
 * @brief   Calendar date and time to seconds since 1970 and back, with no time
 *          zone: the C library's mktime() and localtime() apply the TZ rule,
 *          which is the watch's displayed zone, not necessarily the phone's.
 ******************************************************************************
 */

#ifndef CIVIL_TIME_HPP
#define CIVIL_TIME_HPP

#include <cstdint>
#include <ctime>

namespace CivilTime {

/**
 * @brief   Days from 1970-01-01 to a date in the proleptic Gregorian calendar.
 * @param   y: Year, e.g. 2026.
 * @param   m: Month, 1 to 12.
 * @param   d: Day of the month, 1 to 31.
 */
constexpr int64_t daysFromCivil(int64_t y, int m, int d)
{
    y -= m <= 2;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const int64_t yoe = y - era * 400;                                   // [0, 399]
    const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;  // [0, 365]
    const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;           // [0, 146096]
    return era * 146097 + doe - 719468;
}

/**
 * @brief   Day of the week of a day count from daysFromCivil(): 0 is Sunday.
 */
constexpr int weekdayFromDays(int64_t days)
{
    return static_cast<int>(days >= -4 ? (days + 4) % 7 : (days + 5) % 7 + 6);
}

/**
 * @brief   Days in a month.
 */
constexpr int daysInMonth(int64_t y, int m)
{
    if (m == 2) {
        const bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
        return leap ? 29 : 28;
    }
    return (m == 4 || m == 6 || m == 9 || m == 11) ? 30 : 31;
}

/**
 * @brief   Seconds since 1970-01-01 00:00 of a calendar date and time, read as
 *          if it were UTC. tm_isdst, tm_wday and tm_yday are ignored; fields
 *          out of range carry over (tm_mon 12 is January of the next year).
 */
inline int64_t toSeconds(const std::tm &t)
{
    int64_t year = t.tm_year + 1900LL + t.tm_mon / 12;
    int mon = t.tm_mon % 12;
    if (mon < 0) {
        mon += 12;
        year -= 1;
    }
    const int64_t days = daysFromCivil(year, mon + 1, 1) + (t.tm_mday - 1);
    return days * 86400 + t.tm_hour * 3600LL + t.tm_min * 60LL + t.tm_sec;
}

/**
 * @brief   Calendar date and time of a count of seconds since 1970, as UTC.
 *          Fills tm_wday and tm_yday; tm_isdst is 0.
 */
inline std::tm fromSeconds(int64_t s)
{
    int64_t days = s / 86400;
    int64_t rem = s % 86400;
    if (rem < 0) {
        rem += 86400;
        days -= 1;
    }

    // Inverse of daysFromCivil().
    const int64_t z = days + 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const int64_t doe = z - era * 146097;
    const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int64_t mp = (5 * doy + 2) / 153;
    const int d = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
    const int m = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
    const int64_t y = yoe + era * 400 + (m <= 2);

    std::tm t{};
    t.tm_year = static_cast<int>(y - 1900);
    t.tm_mon = m - 1;
    t.tm_mday = d;
    t.tm_hour = static_cast<int>(rem / 3600);
    t.tm_min = static_cast<int>(rem % 3600 / 60);
    t.tm_sec = static_cast<int>(rem % 60);
    t.tm_wday = weekdayFromDays(days);
    t.tm_yday = static_cast<int>(days - daysFromCivil(y, 1, 1));
    t.tm_isdst = 0;
    return t;
}

} /* namespace CivilTime */

#endif /* CIVIL_TIME_HPP */
