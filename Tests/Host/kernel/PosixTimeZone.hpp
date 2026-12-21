/**
 ******************************************************************************
 * @file    PosixTimeZone.hpp
 * @brief   A POSIX TZ rule, such as "GMT0BST,M3.5.0/1,M10.5.0", and the UTC
 *          offset it gives at an instant.
 *
 * For the host tests only; the watch does not build this. On the watch,
 * newlib reads the rule (setenv("TZ") and tzset()) and applies it with
 * localtime_r(), and Backend asks newlib for the offset it shows. The host
 * has no newlib, and Windows' C library ignores Mm.w.d dates, so the host
 * cannot ask its own library either. This evaluates the rules itself, as
 * an independent check that every rule in the zone table gives the tz
 * database's offsets (TimeZoneTable_test.cpp).
 *
 * It takes the subset of POSIX the table uses: names, offsets, and DST
 * changes given as Mm.w.d with an optional time. A time from 0 up to 167
 * hours is accepted; a negative one is refused, because newlib reads it as
 * unsigned, so a rule it refuses is one the watch would misread.
 ******************************************************************************
 */

#ifndef POSIX_TIME_ZONE_HPP
#define POSIX_TIME_ZONE_HPP

#include <cstdint>

namespace PosixTimeZone {

/// A DST change: weekday @c day of week @c week (5 = the last) of @c month,
/// at @c time seconds after local midnight.
struct Change {
    uint8_t month = 0;  ///< 1 to 12.
    uint8_t week = 0;   ///< 1 to 5.
    uint8_t day = 0;    ///< 0 (Sunday) to 6.
    int32_t time = 2 * 3600;
};

struct Rule {
    int32_t stdOffset = 0;  ///< Standard time, seconds east of UTC.
    int32_t dstOffset = 0;  ///< DST, seconds east of UTC. Equal to stdOffset without DST.
    bool hasDst = false;
    Change start{};  ///< Into DST, in standard time.
    Change end{};    ///< Out of DST, in DST.
};

/**
 * @brief   Read a POSIX TZ rule.
 * @return  false if @p text is not a rule this reads.
 */
bool parse(const char *text, Rule &rule);

/**
 * @brief   UTC offset in seconds the rule gives at an instant.
 * @param   utc: Seconds since 1970, UTC.
 * @param   isDst: Set to whether DST is in force, if not null.
 */
int32_t offsetAt(const Rule &rule, int64_t utc, bool *isDst = nullptr);

} /* namespace PosixTimeZone */

#endif /* POSIX_TIME_ZONE_HPP */
