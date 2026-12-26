#ifndef REPORTCHART_HPP
#define REPORTCHART_HPP

#include <touchgfx/widgets/Widget.hpp>
#include <touchgfx/hal/HAL.hpp>
#include <touchgfx/lcd/LCD.hpp>

#include "gui/common/GuiConfig.hpp"

/**
 * @brief The two drawings of the morning sleep report, in the style of
 *        GlanceChart: straight into the frame buffer with LCD::fillRect.
 *
 *        TIMELINE  the night from falling asleep to waking as one rounded
 *                  bar: teal where asleep, a gap where awake, dark gray
 *                  where the watch was off the wrist.
 *        NIGHTS    one bar per morning of the last 7, today white, a short
 *                  dark stub for a morning without a value; a dashed white
 *                  line at the average.
 */
class ReportChart : public touchgfx::Widget
{
public:
    enum class Mode : uint8_t { TIMELINE, NIGHTS };

    static constexpr uint8_t kMax = 48;

    /// band: state in the low 2 bits (1 asleep, 2 awake, 3 unworn). With
    /// @p known false the night's detail is gone and the bar is plain gray.
    void setTimeline(const uint8_t* band, uint8_t n, bool known)
    {
        mMode = Mode::TIMELINE;
        copy(band, n);
        mKnown = known;
        invalidate();
    }

    /// One value per morning, 0 = none. @p avg draws the dashed line.
    void setNights(const uint8_t* v, uint8_t n, uint8_t avg)
    {
        mMode = Mode::NIGHTS;
        copy(v, n);
        mLine = avg;
        uint8_t hi = avg;
        for (uint8_t i = 0; i < mN; i++) {
            if (mV[i] > hi) { hi = mV[i]; }
        }
        mMax = static_cast<uint8_t>(hi < 40 ? 40 : (hi > 230 ? 250 : ((hi + 19) / 10) * 10));
        invalidate();
    }

    /// Centre x of slot @p i of @p n, for labels under the bars.
    int16_t slotX(uint8_t i, uint8_t n) const
    {
        return static_cast<int16_t>((2 * i + 1) * getWidth() / (2 * n));
    }

    virtual touchgfx::Rect getSolidRect() const override { return touchgfx::Rect(); }

    virtual void draw(const touchgfx::Rect &a) const override
    {
        if (mMode == Mode::TIMELINE) {
            drawTimeline(a);
        } else {
            drawNights(a);
        }
    }

private:
    void copy(const uint8_t* v, uint8_t n)
    {
        mN = n > kMax ? kMax : n;
        for (uint8_t i = 0; i < mN; i++) {
            mV[i] = v[i];
        }
    }

    int16_t x0Of(uint8_t i) const { return static_cast<int16_t>(static_cast<int32_t>(i) * getWidth() / mN); }
    int16_t x1Of(uint8_t i) const { return static_cast<int16_t>(static_cast<int32_t>(i + 1) * getWidth() / mN); }

    void drawTimeline(const touchgfx::Rect &a) const
    {
        using namespace Gui::Config;
        const int16_t w = getWidth(), h = getHeight();
        if (!mKnown || mN == 0) {
            fill(a, 0, 0, w, h, Color::GRAY_DARK);
        } else {
            for (uint8_t i = 0; i < mN; i++) {
                const uint8_t st = static_cast<uint8_t>(mV[i] & 3u);
                if (st == 1u || st == 3u) {
                    fill(a, x0Of(i), 0, static_cast<int16_t>(x1Of(i) - x0Of(i)), h,
                         st == 1u ? Color::TEAL : Color::GRAY_DARK);
                }
            }
        }
        // round the two ends of the bar
        static const int16_t kInset[2] = { 2, 1 };
        for (int16_t r = 0; r < 2 && r < h / 2; r++) {
            fill(a, 0, r, kInset[r], 1, Color::BLACK);
            fill(a, static_cast<int16_t>(w - kInset[r]), r, kInset[r], 1, Color::BLACK);
            fill(a, 0, static_cast<int16_t>(h - 1 - r), kInset[r], 1, Color::BLACK);
            fill(a, static_cast<int16_t>(w - kInset[r]), static_cast<int16_t>(h - 1 - r), kInset[r], 1, Color::BLACK);
        }
    }

    int16_t yOf(int32_t v) const
    {
        const int16_t top = 2;
        const int16_t hh = static_cast<int16_t>(getHeight() - top);
        int32_t y = top + hh - v * hh / (mMax ? mMax : 1);
        if (y < top) { y = top; }
        if (y > top + hh) { y = top + hh; }
        return static_cast<int16_t>(y);
    }

    void drawNights(const touchgfx::Rect &a) const
    {
        using namespace Gui::Config;
        const int16_t base = getHeight();
        for (uint8_t i = 0; i < mN; i++) {
            const int16_t x0 = static_cast<int16_t>(x0Of(i) + 4);
            const int16_t bw = static_cast<int16_t>(x1Of(i) - 4 - x0);
            if (mV[i] == 0) {
                fill(a, x0, static_cast<int16_t>(base - 3), bw, 3, Color::GRAY_DARK);
                continue;
            }
            int16_t y = yOf(mV[i]);
            if (y > base - 3) { y = static_cast<int16_t>(base - 3); }
            fill(a, x0, y, bw, static_cast<int16_t>(base - y), i + 1 == mN ? Color::WHITE : Color::TEAL);
        }
        if (mLine != 0) {
            const int16_t y = yOf(mLine);
            for (int16_t x = 0; x < getWidth(); x += 8) {
                fill(a, x, y, 4, 2, Color::WHITE);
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

    Mode    mMode = Mode::TIMELINE;
    bool    mKnown = false;
    uint8_t mN = 0;
    uint8_t mMax = 100;
    uint8_t mLine = 0;
    uint8_t mV[kMax]{};
};

#endif // REPORTCHART_HPP
