/**
 ******************************************************************************
 * @file    MotionDay.cpp
 ******************************************************************************
 */

#include "DailyHealth/MotionDay.hpp"

#include <cstring>

namespace DailyHealth
{

void MotionDay::reset(uint32_t dateKey)
{
    mDate = dateKey;
    std::memset(mCells, kNoData, sizeof(mCells));
    mDirty = true;
}

bool MotionDay::restore(uint32_t dateKey, const uint8_t* cells, size_t n)
{
    if (cells == nullptr || n != kMinutes) {
        reset(dateKey);
        return false;
    }
    mDate = dateKey;
    std::memcpy(mCells, cells, kMinutes);
    mDirty = false;
    return true;
}

void MotionDay::restoreFinished(uint32_t dateKey, const uint8_t* cells, size_t n)
{
    if (cells == nullptr || n != kMinutes) {
        return;
    }
    mFinishedDate = dateKey;
    std::memcpy(mFinished, cells, kMinutes);
}

uint8_t MotionDay::encode(uint32_t deltaMs, bool worn)
{
    if (!worn) {
        return kUnworn;
    }
    uint32_t sec = (deltaMs + 500u) / 1000u;
    return static_cast<uint8_t>(sec > 60u ? 60u : sec);
}

void MotionDay::roll(uint32_t newDate)
{
    mFinishedDate = mDate;
    std::memcpy(mFinished, mCells, kMinutes);
    reset(newDate);
}

MotionDay::Tick MotionDay::onMinute(uint32_t dateKey, uint16_t minuteOfDay,
                                    uint32_t motionMs, bool worn)
{
    if (minuteOfDay >= kMinutes) {
        minuteOfDay = kMinutes - 1u;
    }
    // A first tick after boot only seeds the baseline; the minute it
    // would close was partly before the boot.
    if (!mSeeded) {
        mSeeded = true;
        mLastMs = motionMs;
        if (mDate == 0) {
            reset(dateKey);
        } else if (mDate != dateKey) {
            roll(dateKey);
            return Tick::Rolled;
        }
        return Tick::Seeded;
    }

    const uint32_t delta = motionMs - mLastMs;   // unsigned wrap is fine
    mLastMs = motionMs;
    const uint8_t v = encode(delta, worn);

    if (mDate == 0) {
        reset(dateKey);
    }
    if (dateKey == mDate) {
        if (minuteOfDay > 0) {
            mCells[minuteOfDay - 1u] = v;
            mDirty = true;
        }
        return Tick::Booked;
    }
    // New day. A tick at 00:00 closes 23:59 of the day that just ended.
    if (minuteOfDay == 0) {
        mCells[kMinutes - 1u] = v;
    }
    roll(dateKey);
    if (minuteOfDay > 0) {
        mCells[minuteOfDay - 1u] = v;   // jumped (clock set): book here
    }
    return Tick::Rolled;
}

void MotionDay::summarize(uint16_t from, uint16_t to, uint16_t& motionSec, uint16_t& unworn) const
{
    motionSec = 0;
    unworn    = 0;
    if (to > kMinutes) {
        to = kMinutes;
    }
    for (uint16_t i = from; i < to; ++i) {
        if (mCells[i] == kUnworn) {
            ++unworn;
        } else if (mCells[i] <= 60u) {
            motionSec = static_cast<uint16_t>(motionSec + mCells[i]);
        }
    }
}

} // namespace DailyHealth
