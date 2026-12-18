/**
 ******************************************************************************
 * @file    RtcTimeZoneBackup.hpp
 * @brief   Format of the time zone held in an RTC backup register.
 ******************************************************************************
 */

#ifndef RTC_TIME_ZONE_BACKUP_HPP
#define RTC_TIME_ZONE_BACKUP_HPP

#include <cstdint>

namespace Driver
{

namespace RtcTimeZoneBackup
{

// The low half of the register says what the signed high half holds.

/// The offset in minutes. This is the format written.
static constexpr uint16_t skMagicMinutes = 0x32F3;

/// The offset in seconds, as earlier firmware wrote it. Read only: it cannot
/// hold an offset beyond about 9 hours either side of UTC.
static constexpr uint16_t skMagicSeconds = 0x32F2;

/**
 * @brief   Whether the register holds a time zone.
 */
constexpr bool isSet(uint32_t raw)
{
    return (raw & 0xFFFF) == skMagicMinutes || (raw & 0xFFFF) == skMagicSeconds;
}

/**
 * @brief   Register value for a time zone.
 * @param   tz: Offset from UTC in seconds, a whole number of minutes.
 */
constexpr uint32_t encode(int tz)
{
    return (static_cast<uint32_t>(static_cast<uint16_t>(tz / 60)) << 16) | skMagicMinutes;
}

/**
 * @brief   Time zone held in the register.
 * @return  Offset from UTC in seconds, 0 if none is held.
 */
constexpr int decode(uint32_t raw)
{
    if (!isSet(raw)) {
        return 0;
    }
    const int value = static_cast<int16_t>(raw >> 16);
    return (raw & 0xFFFF) == skMagicMinutes ? value * 60 : value;
}

} /* namespace RtcTimeZoneBackup */

} /* namespace Driver */

#endif // RTC_TIME_ZONE_BACKUP_HPP
