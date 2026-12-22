/**
 ******************************************************************************
 * @file    PhoneTime.hpp
 * @brief   The phone's time, converted with the phone's own UTC offset.
 *
 * The phone sends its local time and, separately, its UTC offset. With Auto,
 * the watch shows the phone's zone and the C library converts with it. With a
 * zone picked on the watch, the C library holds the picked zone's rule, so the
 * phone's time is converted here with the offset the phone last sent (the RTC
 * backup registers: time zone plus DST).
 ******************************************************************************
 */

#ifndef PHONE_TIME_HPP
#define PHONE_TIME_HPP

#include <cstdint>
#include <ctime>

#include "Time/CivilTime.hpp"

namespace PhoneTime {

/**
 * @brief   The phone's UTC offset in seconds, from the RTC backup registers.
 * @param   timeZone: Rtc::getTimeZone(), 0 until the phone sets it.
 * @param   dstOffset: Rtc::getDstOffset(), -1 until the phone sets it.
 */
constexpr int utcOffset(int timeZone, int dstOffset) { return timeZone + (dstOffset > 0 ? dstOffset : 0); }

/**
 * @brief   UTC, in seconds since 1970, of the phone's local time.
 * @param   local: The phone's local date and time.
 * @param   phoneOffset: The phone's UTC offset in seconds, DST included.
 */
inline int64_t localToUtc(const std::tm &local, int phoneOffset) { return CivilTime::toSeconds(local) - phoneOffset; }

/**
 * @brief   How long ago, in seconds, the phone's local time @p local was.
 *          Negative if it is ahead of the watch's clock.
 * @param   phoneOffset: The phone's UTC offset in seconds, DST included.
 * @param   utcNow: Current UTC, in seconds since 1970.
 */
inline int64_t age(const std::tm &local, int phoneOffset, int64_t utcNow)
{
    return utcNow - localToUtc(local, phoneOffset);
}

/**
 * @brief   UTC after the phone's offset changes from @p oldOffset to @p newOffset.
 *
 * Keeps the phone's local time, as Auto does: a time the phone sent before
 * its new offset arrived was converted with the old one, and this repairs it.
 * A time already converted with the new offset is moved too, and repaired by
 * the phone's next time write.
 *
 * @param   utc: Current UTC, in seconds since 1970.
 */
constexpr int64_t afterOffsetChange(int64_t utc, int oldOffset, int newOffset) { return utc + oldOffset - newOffset; }

} /* namespace PhoneTime */

#endif /* PHONE_TIME_HPP */
