/**
 ******************************************************************************
 * @file    MotionDay.hpp
 * @brief   Seconds of motion per minute for one local day (sleep detection).
 *
 *          One byte per minute of the day:
 *            0..60  seconds the BMI270 motion detector was in motion
 *            0xFE   the activity FSM counted the watch as not worn
 *            0xFF   no data (watch off, rebooting, or clock not set)
 *
 *          Fed once per minute with the monotonic motion time from boot;
 *          it books the delta into the minute that just ended. It costs
 *          no sensor time: the accelerometer and its motion interrupts
 *          already run all day for wear detection and steps.
 *
 *          Pure logic, no OS or file access: the owner saves and restores
 *          the cells.
 ******************************************************************************
 */

#ifndef COMPONENT_DAILY_HEALTH_MOTION_DAY_HPP
#define COMPONENT_DAILY_HEALTH_MOTION_DAY_HPP

#include <cstddef>
#include <cstdint>

namespace DailyHealth
{

class MotionDay
{
public:
    static constexpr size_t  kMinutes = 1440;
    static constexpr uint8_t kUnworn  = 0xFE;
    static constexpr uint8_t kNoData  = 0xFF;

    /// yyyymmdd, 0 = no day open yet.
    uint32_t dateKey() const { return mDate; }
    const uint8_t* cells() const { return mCells; }
    bool dirty() const { return mDirty; }
    void clearDirty() { mDirty = false; }

    /// Open @p dateKey with every minute unknown.
    void reset(uint32_t dateKey);

    /// Open @p dateKey with cells read back from storage (after a reboot).
    /// Returns false (and resets) if @p n is not kMinutes.
    bool restore(uint32_t dateKey, const uint8_t* cells, size_t n);

    enum class Tick : uint8_t
    {
        Booked,    ///< The minute was written into the open day.
        Rolled,    ///< The open day finished: save finished() before the next tick.
        Seeded     ///< First sample since boot: nothing to book yet.
    };

    /**
     * @brief Book the minute that just ended.
     * @param dateKey     yyyymmdd of the local time now.
     * @param minuteOfDay local minute now (0..1439); the booked minute is the
     *                    previous one, so a tick at 00:00 closes 23:59.
     * @param motionMs    monotonic motion time from boot.
     * @param worn        FSM worn state now.
     */
    Tick onMinute(uint32_t dateKey, uint16_t minuteOfDay, uint32_t motionMs, bool worn);

    /// After Tick::Rolled: the finished day and its cells.
    uint32_t finishedDateKey() const { return mFinishedDate; }
    const uint8_t* finished() const { return mFinished; }

    /// Fill finished() with @p dateKey read back from storage, for a day that
    /// did not roll over in this boot (the evening half of a night).
    void restoreFinished(uint32_t dateKey, const uint8_t* cells, size_t n);

    /// Forget the boot baseline (call after a gap such as a clock change).
    void reseed() { mSeeded = false; }

    /// Sum of motion seconds and unworn minutes over [from, to) of the open day.
    void summarize(uint16_t from, uint16_t to, uint16_t& motionSec, uint16_t& unworn) const;

    static uint8_t encode(uint32_t deltaMs, bool worn);

private:
    uint32_t mDate         = 0;
    uint32_t mFinishedDate = 0;
    uint32_t mLastMs       = 0;
    bool     mSeeded       = false;
    bool     mDirty        = false;
    uint8_t  mCells[kMinutes];
    uint8_t  mFinished[kMinutes];

    void roll(uint32_t newDate);
};

} // namespace DailyHealth

#endif // COMPONENT_DAILY_HEALTH_MOTION_DAY_HPP
