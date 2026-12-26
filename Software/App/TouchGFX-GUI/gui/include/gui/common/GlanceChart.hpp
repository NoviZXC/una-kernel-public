#ifndef GLANCECHART_HPP
#define GLANCECHART_HPP

#include <touchgfx/widgets/Widget.hpp>
#include <touchgfx/hal/HAL.hpp>
#include <touchgfx/lcd/LCD.hpp>

#include "gui/common/GuiConfig.hpp"

/**
 * @brief The charts of the step, activity, battery and sleep-HRV glance
 *        details, in the style of HrChart: dotted lines at the hours, drawn
 *        straight into the frame buffer with LCD::fillRect.
 *
 *        BARS     one bar per slice, the current one white, empty slices a
 *                 dark tick on the baseline.
 *        BATTERY  a 3 px line of the battery %, area under it filled; green
 *                 where a cable was in, a gray band where the watch was off
 *                 (no point), an amber mark on the baseline during exercise.
 *        HRV      one bar per 20-min slot of the night, a dashed white line
 *                 at the night value.
 */
class GlanceChart : public touchgfx::Widget
{
public:
    enum class Mode : uint8_t { BARS, BATTERY, HRV };

    static constexpr uint8_t kMaxPoints = 72;
    static constexpr uint8_t kMaxHours  = 6;
    static constexpr uint8_t kNone      = 0xFF;
    static constexpr uint8_t kUsb       = 0x01;
    static constexpr uint8_t kExercise  = 0x02;

    void setBars(const uint16_t* v, uint8_t n, uint16_t firstMinute, uint16_t stepMinutes,
                 uint8_t nowIdx, uint8_t hourEvery)
    {
        mMode = Mode::BARS;
        mN = n > kMaxPoints ? kMaxPoints : n;
        mNow = nowIdx;
        mMax16 = 0;
        for (uint8_t i = 0; i < mN; i++) {
            mV16[i] = v[i];
            if (v[i] > mMax16) { mMax16 = v[i]; }
        }
        hours(firstMinute, stepMinutes, hourEvery, false);
        invalidate();
    }

    void setBattery(const uint8_t* pct, const uint8_t* flags, uint8_t n, uint16_t firstMinute,
                    uint16_t stepMinutes, uint8_t hourEvery)
    {
        mMode = Mode::BATTERY;
        mN = n > kMaxPoints ? kMaxPoints : n;
        uint8_t lo = 100, hi = 0;
        mHasData = false;
        for (uint8_t i = 0; i < mN; i++) {
            mV8[i] = pct[i];
            mF[i] = flags[i];
            if (pct[i] != kNone) {
                mHasData = true;
                if (pct[i] < lo) { lo = pct[i]; }
                if (pct[i] > hi) { hi = pct[i]; }
            }
        }
        if (!mHasData) { lo = 80; hi = 100; }
        // Top on a multiple of 5 above the highest, at least 20 points of
        // range so a slow day does not look like a cliff.
        uint16_t top = static_cast<uint16_t>(((hi + 1 + 4) / 5) * 5);
        if (top > 100) { top = 100; }
        int16_t bot = static_cast<int16_t>(static_cast<int16_t>(top) - 20);
        if (static_cast<int16_t>(lo) - 2 < bot) {
            bot = static_cast<int16_t>(((lo > 2 ? lo - 2 : 0) / 5) * 5);
        }
        if (bot < 0) { bot = 0; }
        mMin = static_cast<uint8_t>(bot);
        mMax = static_cast<uint8_t>(top);
        hours(firstMinute, stepMinutes, hourEvery, true);
        invalidate();
    }

    void setHrv(const uint8_t* ms, uint8_t n, uint16_t firstMinute, uint16_t stepMinutes,
                uint8_t lineMs)
    {
        mMode = Mode::HRV;
        mN = n > kMaxPoints ? kMaxPoints : n;
        mLine = lineMs;
        uint8_t hi = lineMs;
        mHasData = false;
        for (uint8_t i = 0; i < mN; i++) {
            mV8[i] = ms[i];
            if (ms[i] != 0) { mHasData = true; }
            if (ms[i] > hi) { hi = ms[i]; }
        }
        uint16_t top = static_cast<uint16_t>(((hi + 9) / 10) * 10);
        if (top < 40) { top = 40; }
        if (top > 250) { top = 250; }
        mMax = static_cast<uint8_t>(top);
        mMin = 0;
        hours(firstMinute, stepMinutes, 2, false);
        invalidate();
    }

    uint8_t scaleMin() const { return mMin; }
    uint8_t scaleMax() const { return mMax; }
    uint8_t hourCount() const { return mHourCount; }
    int16_t hourX(uint8_t i) const { return mHourX[i]; }
    uint8_t hour(uint8_t i) const { return mHour[i]; }

    virtual touchgfx::Rect getSolidRect() const override { return touchgfx::Rect(); }

    virtual void draw(const touchgfx::Rect &a) const override
    {
        using namespace Gui::Config;
        const int16_t h = getHeight();
        for (uint8_t i = 0; i < mHourCount; i++) {
            for (int16_t y = 0; y < h; y += 4) {
                fill(a, mHourX[i], y, 1, 2, Color::GRAY_DARK);
            }
        }
        switch (mMode) {
        case Mode::BARS:    drawBars(a); break;
        case Mode::BATTERY: drawBattery(a); break;
        case Mode::HRV:     drawHrv(a); break;
        }
        fill(a, 0, static_cast<int16_t>(h - 1), getWidth(), 1, Color::GRAY_DARK);
    }

private:
    static constexpr int16_t kTop = 4;
    static constexpr int16_t kRightPad = 4;

    void hours(uint16_t firstMinute, uint16_t step, uint8_t every, bool pointsAreEnds)
    {
        mHourCount = 0;
        if (mN == 0 || step == 0) {
            return;
        }
        const uint32_t span = static_cast<uint32_t>(mN) * step;
        const int16_t w = plotW();
        for (uint32_t k = 1; k < span && mHourCount < kMaxHours; k++) {
            const uint32_t m = (firstMinute + k) % 1440u;
            if (m % 60u != 0u || (m / 60u) % every != 0u) {
                continue;
            }
            int32_t x;
            if (pointsAreEnds) {
                x = static_cast<int32_t>(k) * (w - 1) / static_cast<int32_t>(span - step);
            } else {
                x = static_cast<int32_t>(k) * w / static_cast<int32_t>(span);
            }
            if (x < 2 || x > w - 2) {
                continue;
            }
            mHourX[mHourCount] = static_cast<int16_t>(x);
            mHour[mHourCount] = static_cast<uint8_t>(m / 60u);
            mHourCount++;
        }
    }

    int16_t plotW() const { return static_cast<int16_t>(getWidth() - kRightPad); }

    int16_t yOf(int32_t v) const
    {
        const int16_t hh = static_cast<int16_t>(getHeight() - 2 - kTop);
        const int32_t range = mMax > mMin ? (mMax - mMin) : 1;
        int32_t y = kTop + hh - (v - mMin) * hh / range;
        if (y < kTop) { y = kTop; }
        if (y > kTop + hh) { y = kTop + hh; }
        return static_cast<int16_t>(y);
    }

    void drawBars(const touchgfx::Rect &a) const
    {
        using namespace Gui::Config;
        const int16_t w = plotW();
        const int16_t base = static_cast<int16_t>(getHeight() - 1);
        const int16_t room = static_cast<int16_t>(base - kTop - 2);
        for (uint8_t i = 0; i < mN; i++) {
            const int16_t x0 = static_cast<int16_t>(static_cast<int32_t>(i) * w / mN + 1);
            const int16_t x1 = static_cast<int16_t>(static_cast<int32_t>(i + 1) * w / mN - 2);
            const int16_t bw = static_cast<int16_t>(x1 - x0 + 1);
            if (mV16[i] == 0 || mMax16 == 0) {
                if (i <= mNow) {
                    fill(a, x0, static_cast<int16_t>(base - 1), bw, 1, Color::GRAY_DARK);
                }
                continue;
            }
            int16_t bh = static_cast<int16_t>(static_cast<int32_t>(mV16[i]) * room / mMax16);
            if (bh < 3) { bh = 3; }
            fill(a, x0, static_cast<int16_t>(base - bh), bw, bh, i == mNow ? Color::WHITE : Color::TEAL);
        }
    }

    void drawBattery(const touchgfx::Rect &a) const
    {
        using namespace Gui::Config;
        if (mN < 2) {
            return;
        }
        const int16_t w = plotW();
        const int16_t h = getHeight();
        auto xOf = [&](int32_t i) { return static_cast<int16_t>(i * (w - 1) / (mN - 1)); };
        // Bands first: off (no point) gray, cable green.
        for (uint8_t i = 0; i < mN; i++) {
            const int16_t xa = i == 0 ? 0 : static_cast<int16_t>((xOf(i - 1) + xOf(i)) / 2);
            const int16_t xb = i + 1 >= mN ? w : static_cast<int16_t>((xOf(i) + xOf(i + 1)) / 2);
            if (mV8[i] == kNone) {
                // Only between two logged points: before the first log is
                // "not recorded yet", not "off".
                bool before = false, after = false;
                for (uint8_t j = 0; j < i; j++) { if (mV8[j] != kNone) { before = true; break; } }
                for (uint8_t j = static_cast<uint8_t>(i + 1); j < mN; j++) { if (mV8[j] != kNone) { after = true; break; } }
                if (before && after) {
                    for (int16_t y = kTop; y < h - 1; y += 3) {
                        fill(a, xa, y, static_cast<int16_t>(xb - xa), 1, Color::GRAY_DARK);
                    }
                }
            } else if (mF[i] & kUsb) {
                fill(a, xa, kTop, static_cast<int16_t>(xb - xa), static_cast<int16_t>(h - 1 - kTop), Color::DARK_GREEN);
            }
        }
        // Line and area, joining neighbouring points only.
        int16_t lastX = -1, lastY = -1;
        for (uint8_t i = 0; i + 1 < mN; i++) {
            if (mV8[i] == kNone || mV8[i + 1] == kNone) {
                continue;
            }
            const int16_t x0 = xOf(i), x1 = xOf(i + 1);
            const int16_t y0 = yOf(mV8[i]), y1 = yOf(mV8[i + 1]);
            const bool usb = (mF[i + 1] & kUsb) != 0;
            int16_t prev = y0;
            for (int16_t x = x0; x <= x1; x++) {
                const int16_t y = static_cast<int16_t>(y0 + (y1 - y0) * (x - x0) / (x1 > x0 ? (x1 - x0) : 1));
                if (!usb) {
                    fill(a, x, static_cast<int16_t>(y + 2), 1, static_cast<int16_t>(h - 1 - (y + 2)), Color::TEAL_DARK);
                }
                int16_t top = static_cast<int16_t>((prev < y ? prev : y) - 1);
                int16_t bot = static_cast<int16_t>((prev > y ? prev : y) + 1);
                fill(a, x, top, 1, static_cast<int16_t>(bot - top + 1), usb ? Color::GREEN : Color::TEAL);
                prev = y;
            }
            lastX = x1;
            lastY = y1;
        }
        // Exercise: amber marks on the baseline.
        for (uint8_t i = 0; i < mN; i++) {
            if (mV8[i] != kNone && (mF[i] & kExercise)) {
                fill(a, static_cast<int16_t>(xOf(i) - 2), static_cast<int16_t>(h - 5), 5, 4, Color::YELLOW_DARK);
            }
        }
        // Top of the scale, dotted.
        for (int16_t x = 0; x < w; x += 6) {
            fill(a, x, kTop, 2, 1, Color::GRAY_DARK);
        }
        if (lastX >= 0 && lastX >= w - 2) {
            fill(a, static_cast<int16_t>(lastX - 3), static_cast<int16_t>(lastY - 2), 7, 5, Color::WHITE);
            fill(a, static_cast<int16_t>(lastX - 2), static_cast<int16_t>(lastY - 3), 5, 7, Color::WHITE);
        }
    }

    void drawHrv(const touchgfx::Rect &a) const
    {
        using namespace Gui::Config;
        const int16_t w = plotW();
        const int16_t base = static_cast<int16_t>(getHeight() - 1);
        for (uint8_t i = 0; i < mN; i++) {
            if (mV8[i] == 0) {
                continue;
            }
            const int16_t x0 = static_cast<int16_t>(static_cast<int32_t>(i) * w / mN + 1);
            const int16_t x1 = static_cast<int16_t>(static_cast<int32_t>(i + 1) * w / mN - 1);
            const int16_t y = yOf(mV8[i]);
            fill(a, x0, y, static_cast<int16_t>(x1 - x0 + 1), static_cast<int16_t>(base - y), Color::TEAL);
        }
        if (mLine != 0) {
            const int16_t y = yOf(mLine);
            for (int16_t x = 0; x < w; x += 8) {
                fill(a, x, y, 4, 1, Color::WHITE);
            }
        }
    }

    void fill(const touchgfx::Rect &a, int16_t x, int16_t y, int16_t w, int16_t h,
              touchgfx::colortype color) const
    {
        if (w <= 0 || h <= 0) {
            return;
        }
        touchgfx::Rect r(x, y, w, h);
        r &= touchgfx::Rect(0, 0, getWidth(), getHeight());
        r &= a;
        if (r.isEmpty()) {
            return;
        }
        translateRectToAbsolute(r);
        touchgfx::HAL::lcd().fillRect(r, color, 255);
    }

    Mode     mMode = Mode::BARS;
    uint8_t  mN = 0;
    uint8_t  mNow = 0;
    uint8_t  mMin = 0;
    uint8_t  mMax = 100;
    uint8_t  mLine = 0;
    bool     mHasData = false;
    uint16_t mMax16 = 0;
    uint16_t mV16[kMaxPoints]{};
    uint8_t  mV8[kMaxPoints]{};
    uint8_t  mF[kMaxPoints]{};
    uint8_t  mHourCount = 0;
    int16_t  mHourX[kMaxHours]{};
    uint8_t  mHour[kMaxHours]{};
};

#endif // GLANCECHART_HPP
