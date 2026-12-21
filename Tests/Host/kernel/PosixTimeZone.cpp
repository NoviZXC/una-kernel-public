/**
 ******************************************************************************
 * @file    PosixTimeZone.cpp
 * @brief   A POSIX TZ rule and the UTC offset it gives at an instant. For
 *          the host tests only: see PosixTimeZone.hpp.
 ******************************************************************************
 */

#include "PosixTimeZone.hpp"

#include "Time/CivilTime.hpp"

namespace PosixTimeZone {

namespace {

constexpr int kNameMin = 3;
constexpr int kNameMax = 10;  // newlib's TZNAME_MAX

bool isAlpha(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }
bool isDigit(char c) { return c >= '0' && c <= '9'; }

// A zone name: letters, or anything newlib takes between '<' and '>'.
bool parseName(const char *&p)
{
    int n = 0;
    if (*p == '<') {
        ++p;
        while (isAlpha(*p) || isDigit(*p) || *p == '+' || *p == '-') {
            ++p;
            ++n;
        }
        if (*p != '>') {
            return false;
        }
        ++p;
    } else {
        while (isAlpha(*p)) {
            ++p;
            ++n;
        }
    }
    return n >= kNameMin && n <= kNameMax;
}

// An unsigned number of up to three digits.
bool parseNumber(const char *&p, int &value)
{
    if (!isDigit(*p)) {
        return false;
    }
    value = 0;
    for (int i = 0; i < 3 && isDigit(*p); ++i) {
        value = value * 10 + (*p++ - '0');
    }
    return !isDigit(*p);
}

// hh[:mm[:ss]], in seconds.
bool parseHms(const char *&p, int maxHours, int32_t &seconds)
{
    int h = 0;
    int m = 0;
    int s = 0;
    if (!parseNumber(p, h) || h > maxHours) {
        return false;
    }
    if (*p == ':') {
        ++p;
        if (!parseNumber(p, m) || m > 59) {
            return false;
        }
        if (*p == ':') {
            ++p;
            if (!parseNumber(p, s) || s > 59) {
                return false;
            }
        }
    }
    seconds = h * 3600 + m * 60 + s;
    return true;
}

// A POSIX offset, which counts west of UTC, as seconds east of it.
bool parseOffset(const char *&p, int32_t &east)
{
    int sign = 1;
    if (*p == '+' || *p == '-') {
        sign = *p == '-' ? -1 : 1;
        ++p;
    }
    int32_t west = 0;
    if (!parseHms(p, 24, west)) {
        return false;
    }
    east = -sign * west;
    return true;
}

// Mm.w.d[/time]. Only Mm.w.d: the Jn and n forms are not in the table.
bool parseChange(const char *&p, Change &c)
{
    int m = 0;
    int w = 0;
    int d = 0;
    if (*p++ != 'M' || !parseNumber(p, m) || *p++ != '.' || !parseNumber(p, w) || *p++ != '.' || !parseNumber(p, d)) {
        return false;
    }
    if (m < 1 || m > 12 || w < 1 || w > 5 || d > 6) {
        return false;
    }
    c.month = static_cast<uint8_t>(m);
    c.week = static_cast<uint8_t>(w);
    c.day = static_cast<uint8_t>(d);
    c.time = 2 * 3600;
    if (*p == '/') {
        ++p;
        if (*p == '+') {
            ++p;
        }
        // No '-': newlib reads the hour as unsigned and would wrap it.
        if (!parseHms(p, 167, c.time)) {
            return false;
        }
    }
    return true;
}

// Local seconds since 1970 at which a change happens in a year.
int64_t localSecondsOf(int64_t year, const Change &c)
{
    const int64_t first = CivilTime::daysFromCivil(year, c.month, 1);
    int day = 1 + (c.day - CivilTime::weekdayFromDays(first) + 7) % 7 + (c.week - 1) * 7;
    while (day > CivilTime::daysInMonth(year, c.month)) {
        day -= 7;  // Week 5 is the last such weekday of the month.
    }
    return (first + day - 1) * 86400 + c.time;
}

}  // namespace

bool parse(const char *text, Rule &rule)
{
    if (text == nullptr) {
        return false;
    }

    Rule r{};
    const char *p = text;
    if (!parseName(p) || !parseOffset(p, r.stdOffset)) {
        return false;
    }
    r.dstOffset = r.stdOffset;

    if (*p != '\0') {
        if (!parseName(p)) {
            return false;
        }
        r.hasDst = true;
        r.dstOffset = r.stdOffset + 3600;
        if (*p != ',' && *p != '\0' && !parseOffset(p, r.dstOffset)) {
            return false;
        }

        if (*p == ',') {
            ++p;
            if (!parseChange(p, r.start) || *p++ != ',' || !parseChange(p, r.end)) {
                return false;
            }
        } else {
            // A DST name with no dates: the US rule, as newlib uses.
            r.start = Change{3, 2, 0, 2 * 3600};
            r.end = Change{11, 1, 0, 2 * 3600};
        }
    }

    if (*p != '\0') {
        return false;
    }
    rule = r;
    return true;
}

int32_t offsetAt(const Rule &rule, int64_t utc, bool *isDst)
{
    bool dst = false;
    if (rule.hasDst) {
        const int64_t year = CivilTime::fromSeconds(utc + rule.stdOffset).tm_year + 1900LL;
        const int64_t start = localSecondsOf(year, rule.start) - rule.stdOffset;
        const int64_t end = localSecondsOf(year, rule.end) - rule.dstOffset;
        if (start < end) {
            dst = utc >= start && utc < end;  // Northern hemisphere
        } else {
            dst = utc < end || utc >= start;  // Southern: DST spans the new year
        }
    }

    if (isDst != nullptr) {
        *isDst = dst;
    }
    return dst ? rule.dstOffset : rule.stdOffset;
}

} /* namespace PosixTimeZone */
