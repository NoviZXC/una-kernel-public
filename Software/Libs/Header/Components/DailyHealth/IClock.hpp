/**
 ******************************************************************************
 * @file    IClock.hpp
 * @brief   Time-source abstraction for the Daily Health subsystem.
 *
 *          Exists so unit tests can drive Service with deterministic,
 *          fast-forwarding clocks.
 ******************************************************************************
 */

#ifndef COMPONENT_DAILY_HEALTH_ICLOCK_HPP
#define COMPONENT_DAILY_HEALTH_ICLOCK_HPP

#include <ctime>

namespace DailyHealth
{

class IClock
{
public:
    virtual ~IClock() = default;

    /**
     * @brief Local-time view of the current wall clock.
     *
     * Used for day-rollover detection and for HR-slot indexing
     * (hour, minute). Implementations must be thread-safe.
     */
    virtual std::tm now() const = 0;

    /**
     * @brief Whether now() is a real local date.
     *
     * False until both the time and the time zone are set after the RTC
     * loses power - a PMIC power cycle restarts it at 2000-01-01 with no
     * zone, and the zone comes from the phone or is picked on the watch.
     * It turns false again when a picked zone is dropped with none from a
     * phone to go back to. Each is flagged valid after it is set, and
     * invalid before it is dropped, so a time is real if isValid() is true
     * both before and after now().
     */
    virtual bool isValid() const = 0;
};

} // namespace DailyHealth

#endif // COMPONENT_DAILY_HEALTH_ICLOCK_HPP
