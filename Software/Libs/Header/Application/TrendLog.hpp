/**
 ******************************************************************************
 * @file    TrendLog.hpp
 * @brief   Last 48 hours in 10-minute slots, for the glance details: steps,
 *          active minutes, battery and whether a cable was in or an activity
 *          app was open.
 *
 *          Steps and active minutes come from the day totals DailyHealth
 *          already keeps (the difference between two minutes is booked to
 *          the slot); battery from Power. Nothing new is measured.
 *
 *          A slot that never got a tick (watch off, rebooting, clock not
 *          set) is simply absent: the battery detail draws it as a gap.
 *
 *          Pure logic, no OS or file access: the owner saves and restores
 *          the bytes (raw(), rawSize(), restore()).
 ******************************************************************************
 */

#ifndef APPLICATION_TREND_LOG_HPP
#define APPLICATION_TREND_LOG_HPP

#include <cstddef>
#include <cstdint>
#include <cstring>

class TrendLog
{
public:
    static constexpr uint16_t kSlots    = 288;          // 48 h of 10 min
    static constexpr uint32_t kMagic    = 0x31445254u;  // "TRD1"
    static constexpr uint8_t  kUsb      = 0x01;
    static constexpr uint8_t  kExercise = 0x02;
    static constexpr uint8_t  kNoPct    = 0xFF;

    struct Slot
    {
        uint32_t id;       ///< local minutes since 1970 / 10; 0 = empty
        uint16_t steps;
        uint8_t  active;   ///< active minutes
        uint8_t  pctX2;    ///< battery % x 2 (0..200), kNoPct if none
        uint8_t  flags;
        uint8_t  _pad[3];
    };

    /**
     * @brief One-minute tick.
     * @param slotId     local minutes since 1970 / 10 (see slotOf()).
     * @param daySteps   today's steps so far (DailyHealth).
     * @param dayActive  today's active minutes so far (DailyHealth).
     *
     * A new day is told by the day totals going down, not by the clock:
     * DailyHealth closes its day on its own thread, so at 00:00 this tick
     * can see the new date with yesterday's totals still in place.
     * @return true when a new slot was opened, so the owner can save.
     */
    bool tick(uint32_t slotId, uint32_t daySteps, uint32_t dayActive,
              float batteryPct, bool usb, bool exercise)
    {
        uint32_t dSteps = 0;
        uint32_t dActive = 0;
        if (mSeeded) {
            const bool newDay = daySteps < mLastSteps || dayActive < mLastActive;
            dSteps  = newDay ? daySteps  : daySteps  - mLastSteps;
            dActive = newDay ? dayActive : dayActive - mLastActive;
        }
        mSeeded     = true;
        mLastSteps  = daySteps;
        mLastActive = dayActive;

        bool opened = false;
        Slot& s = mHdr.slots[mHdr.head];
        Slot* cur = &s;
        if (s.id != slotId) {
            mHdr.head = static_cast<uint16_t>((mHdr.head + 1u) % kSlots);
            cur = &mHdr.slots[mHdr.head];
            *cur = Slot{};
            cur->id = slotId;
            cur->pctX2 = kNoPct;
            opened = true;
        }
        const uint32_t st = cur->steps + dSteps;
        cur->steps = static_cast<uint16_t>(st > 0xFFFFu ? 0xFFFFu : st);
        const uint32_t ac = cur->active + dActive;
        cur->active = static_cast<uint8_t>(ac > 255u ? 255u : ac);
        float p = batteryPct < 0.0f ? 0.0f : (batteryPct > 100.0f ? 100.0f : batteryPct);
        cur->pctX2 = static_cast<uint8_t>(p * 2.0f + 0.5f);
        if (usb) {
            cur->flags |= kUsb;
        }
        if (exercise) {
            cur->flags |= kExercise;
        }
        return opened;
    }

    /// The slot with this id, or nullptr if none was logged.
    const Slot* find(uint32_t slotId) const
    {
        if (slotId == 0) {
            return nullptr;
        }
        // Newest first: lookups are almost always for recent slots.
        uint16_t i = mHdr.head;
        for (uint16_t n = 0; n < kSlots; n++) {
            if (mHdr.slots[i].id == slotId) {
                return &mHdr.slots[i];
            }
            if (mHdr.slots[i].id != 0 && mHdr.slots[i].id < slotId) {
                return nullptr;     // walked past it: ids fall going back
            }
            i = static_cast<uint16_t>(i == 0 ? kSlots - 1 : i - 1);
        }
        return nullptr;
    }

    /// Days from 1970-01-01 of a civil date (Howard Hinnant's algorithm).
    static int32_t daysFromCivil(int32_t y, uint32_t m, uint32_t d)
    {
        y -= m <= 2 ? 1 : 0;
        const int32_t era = (y >= 0 ? y : y - 399) / 400;
        const uint32_t yoe = static_cast<uint32_t>(y - era * 400);
        const uint32_t doy = (153 * (m + (m > 2 ? static_cast<uint32_t>(-3) : 9)) + 2) / 5 + d - 1;
        const uint32_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
        return era * 146097 + static_cast<int32_t>(doe) - 719468;
    }

    /// Slot id of a local date and minute of day.
    static uint32_t slotOf(int32_t year, uint32_t mon, uint32_t mday, uint32_t minuteOfDay)
    {
        const int64_t mins = static_cast<int64_t>(daysFromCivil(year, mon, mday)) * 1440 + minuteOfDay;
        return static_cast<uint32_t>(mins / 10);
    }

    const uint8_t* raw() const { return reinterpret_cast<const uint8_t*>(&mHdr); }
    static constexpr size_t rawSize() { return sizeof(Header); }

    bool restore(const uint8_t* data, size_t n)
    {
        if (n != sizeof(Header)) {
            return false;
        }
        Header h;
        std::memcpy(&h, data, n);
        if (h.magic != kMagic || h.head >= kSlots) {
            return false;
        }
        mHdr = h;
        return true;
    }

private:
    struct Header
    {
        uint32_t magic = kMagic;
        uint16_t head = 0;
        uint16_t _pad = 0;
        Slot     slots[kSlots]{};
    };
    Header   mHdr{};
    bool     mSeeded = false;
    uint32_t mLastSteps = 0;
    uint32_t mLastActive = 0;
};

#endif // APPLICATION_TREND_LOG_HPP
