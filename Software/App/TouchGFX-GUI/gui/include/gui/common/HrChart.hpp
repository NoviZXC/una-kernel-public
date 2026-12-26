#ifndef HRCHART_HPP
#define HRCHART_HPP

#include <touchgfx/widgets/Widget.hpp>
#include <touchgfx/hal/HAL.hpp>
#include <touchgfx/lcd/LCD.hpp>

#include "gui/common/GuiConfig.hpp"
#include <gui/model/Model.hpp>   // B2GEvent::HrHistory

/**
 * @brief Heart rate over time, drawn to be read at a glance on the wrist:
 *        a 3 px line with the area under it filled, amber where it is at or
 *        above kHighHr, a dashed white line at the window's average, a dotted
 *        vertical line at each full hour and a dot at "now". The line breaks
 *        where no reading came for more than kMaxGapMinutes (watch off the
 *        wrist), and short gaps are bridged.
 *
 *        Draws straight into the frame buffer with LCD::fillRect, so it needs
 *        no child widgets and no canvas memory.
 */
class HrChart : public touchgfx::Widget
{
public:
    static constexpr uint16_t kBuckets       = B2GEvent::HrHistory::kBuckets;
    static constexpr uint8_t  kHighHr        = 100;
    static constexpr uint16_t kMaxGapMinutes = 10;
    static constexpr uint8_t  kMaxHours      = 5;
    static constexpr int16_t  kRightPad      = 4;   // room for the "now" dot

    void setData(const B2GEvent::HrHistory &h)
    {
        mMinutes = h.minutes ? h.minutes : 60;
        mAvg = h.avg;
        mHasData = (h.hi != 0);

        // Bridge short gaps by straight lines; leave long ones empty.
        const uint16_t perBucket = static_cast<uint16_t>(mMinutes / kBuckets);
        const uint16_t maxGap = static_cast<uint16_t>(kMaxGapMinutes / (perBucket ? perBucket : 1));
        int16_t last = -1;
        for (uint16_t i = 0; i < kBuckets; i++) {
            mV[i] = h.v[i];
            if (h.v[i] == 0) {
                continue;
            }
            if (last >= 0 && i - last > 1 && (i - last - 1) <= maxGap) {
                for (int16_t j = static_cast<int16_t>(last + 1); j < static_cast<int16_t>(i); j++) {
                    mV[j] = static_cast<uint8_t>(h.v[last] + (h.v[i] - h.v[last]) * (j - last) / (i - last));
                }
            }
            last = static_cast<int16_t>(i);
        }

        const uint8_t lo = mHasData ? h.lo : 50;
        const uint8_t hi = mHasData ? h.hi : 100;
        mMin = static_cast<uint8_t>(((lo > 5 ? lo - 5 : 0) / 10) * 10);
        uint16_t top = static_cast<uint16_t>(((hi + 5 + 9) / 10) * 10);
        if (top < mMin + 30) { top = static_cast<uint16_t>(mMin + 30); }
        if (top > 250) { top = 250; }
        mMax = static_cast<uint8_t>(top);

        // Full hours inside the window, oldest first.
        mHourCount = 0;
        const int32_t firstMinute = static_cast<int32_t>(h.endMinute) - (mMinutes - 1);
        for (uint16_t k = 0; k < mMinutes && mHourCount < kMaxHours; k++) {
            const int32_t m = ((firstMinute + k) % 1440 + 1440) % 1440;
            if (m % 60 == 0) {
                mHourX[mHourCount] = xOfMinute(k);
                mHour[mHourCount] = static_cast<uint8_t>(m / 60);
                mHourCount++;
            }
        }
        invalidate();
    }

    bool hasData() const { return mHasData; }
    uint8_t hourCount() const { return mHourCount; }
    int16_t hourX(uint8_t i) const { return mHourX[i]; }
    uint8_t hour(uint8_t i) const { return mHour[i]; }

    virtual touchgfx::Rect getSolidRect() const override { return touchgfx::Rect(); }

    virtual void draw(const touchgfx::Rect &invalidatedArea) const override
    {
        using namespace Gui::Config;
        const int16_t w = static_cast<int16_t>(getWidth() - kRightPad);
        const int16_t h = getHeight();

        // Full hours: dotted vertical lines
        for (uint8_t i = 0; i < mHourCount; i++) {
            for (int16_t y = 0; y < h; y += 4) {
                fill(invalidatedArea, mHourX[i], y, 1, 2, Color::GRAY_DARK);
            }
        }

        if (mHasData) {
            int16_t prevY = -1;
            int16_t lastX = -1;
            int16_t lastY = -1;
            for (int16_t x = 0; x < w; x++) {
                // Position along the slices, in 1/256 of a slice
                const int32_t pos = static_cast<int32_t>(x) * (kBuckets - 1) * 256 / (w - 1);
                const int32_t i = pos / 256;
                const int32_t f = pos % 256;
                const uint8_t a = mV[i];
                const uint8_t b = (i + 1 < kBuckets) ? mV[i + 1] : 0;
                int32_t v;
                if (a != 0 && b != 0) {
                    v = (a * (256 - f) + b * f) / 256;
                } else if (a != 0 && f < 128) {
                    v = a;
                } else if (b != 0 && f >= 128) {
                    v = b;
                } else {
                    prevY = -1;
                    continue;
                }
                const int16_t y = yOf(static_cast<uint8_t>(v));
                // Area under the line
                fill(invalidatedArea, x, static_cast<int16_t>(y + 2), 1,
                     static_cast<int16_t>(h - 1 - (y + 2)), Color::TEAL_DARK);
                // The line, 3 px thick, joined to the previous column
                int16_t top = static_cast<int16_t>(y - 1);
                int16_t bot = static_cast<int16_t>(y + 1);
                if (prevY >= 0) {
                    if (prevY < y) { top = static_cast<int16_t>(prevY - 1); }
                    if (prevY > y) { bot = static_cast<int16_t>(prevY + 1); }
                }
                const touchgfx::colortype c = (v >= kHighHr) ? Color::YELLOW_DARK : Color::TEAL;
                fill(invalidatedArea, x, top, 1, static_cast<int16_t>(bot - top + 1), c);
                prevY = y;
                lastX = x;
                lastY = y;
            }

            // Average, dashed white
            if (mAvg != 0) {
                const int16_t y = yOf(mAvg);
                for (int16_t x = 0; x < w; x += 8) {
                    fill(invalidatedArea, x, y, 4, 1, Color::WHITE);
                }
            }

            // "Now": a dot at the newest reading if it is at the right edge
            if (lastX >= w - 2) {
                fill(invalidatedArea, static_cast<int16_t>(lastX - 3), static_cast<int16_t>(lastY - 2), 7, 5, Color::WHITE);
                fill(invalidatedArea, static_cast<int16_t>(lastX - 2), static_cast<int16_t>(lastY - 3), 5, 7, Color::WHITE);
            }
        }

        // Baseline
        fill(invalidatedArea, 0, static_cast<int16_t>(h - 1), getWidth(), 1, Color::GRAY_DARK);
    }

private:
    int16_t xOfMinute(uint16_t k) const
    {
        return static_cast<int16_t>(static_cast<int32_t>(k) * (getWidth() - kRightPad - 1) / (mMinutes - 1));
    }

    int16_t yOf(uint8_t v) const
    {
        const int16_t top = 4;                          // room for the line and the dot
        const int16_t h = static_cast<int16_t>(getHeight() - 2 - top);
        int32_t y = top + h - static_cast<int32_t>(v - mMin) * h / (mMax - mMin);
        if (y < top) { y = top; }
        if (y > top + h) { y = top + h; }
        return static_cast<int16_t>(y);
    }

    void fill(const touchgfx::Rect &invalidatedArea, int16_t x, int16_t y, int16_t w, int16_t h,
              touchgfx::colortype color) const
    {
        if (w <= 0 || h <= 0) {
            return;
        }
        touchgfx::Rect r(x, y, w, h);
        r &= touchgfx::Rect(0, 0, getWidth(), getHeight());
        r &= invalidatedArea;
        if (r.isEmpty()) {
            return;
        }
        translateRectToAbsolute(r);
        touchgfx::HAL::lcd().fillRect(r, color, 255);
    }

    uint8_t  mV[kBuckets]{};
    uint8_t  mAvg = 0;
    uint8_t  mMin = 40;
    uint8_t  mMax = 120;
    uint16_t mMinutes = 60;
    bool     mHasData = false;
    uint8_t  mHourCount = 0;
    int16_t  mHourX[kMaxHours]{};
    uint8_t  mHour[kMaxHours]{};
};

#endif // HRCHART_HPP
