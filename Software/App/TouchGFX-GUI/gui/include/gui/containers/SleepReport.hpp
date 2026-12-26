#ifndef SLEEPREPORT_HPP
#define SLEEPREPORT_HPP

#include <touchgfx/containers/Container.hpp>
#include <touchgfx/widgets/Box.hpp>
#include <touchgfx/widgets/Image.hpp>
#include <touchgfx/widgets/TextAreaWithWildcard.hpp>
#include <touchgfx/widgets/canvas/Circle.hpp>
#include <touchgfx/widgets/canvas/Line.hpp>
#include <touchgfx/widgets/canvas/PainterABGR2222.hpp>

#if !defined(SIMULATOR)
#include "GuiBackendInterface.hpp"
#else
#include "../../../../../Libs/Header/Components/Shared/GuiBackendInterface.hpp"
#endif
#include <gui/common/ReportChart.hpp>
#include <gui/containers/SideBarBig.hpp>
#include <gui/containers/Title.hpp>

/**
 * @brief The morning sleep report (experimental): four pages drawn like the
 *        summary pages of the activity apps - Title, big value, labelled
 *        rows between teal rules, the side bar for the page. L1/L2 move
 *        between pages.
 *
 *        0 LAST NIGHT  the night as a ring on a 12-hour dial (a gap where
 *                      awake), time asleep in the middle, how it compares
 *                      with the usual, when it began and ended.
 *        1 OVERNIGHT   three rows: minutes awake, lowest half-hour heart
 *                      rate and night HRV (beta), the last two against
 *                      their averages.
 *        2 7 NIGHTS    the last 7 mornings as bars; R1 switches between
 *                      sleep and HRV.
 *        3 RECOVERY    the score, gray until the baseline has 14 nights,
 *                      and how many it has.
 */
class SleepReport : public touchgfx::Container
{
public:
    static constexpr uint8_t kPages = 4;
    static constexpr uint8_t kWeekPage = 2;

    SleepReport();
    void setup();
    void show(const B2GEvent::SleepReport &r, bool is12h);
    void setPage(uint8_t page, bool animate = false);
    uint8_t page() const { return mPage; }
    void next() { if (mPage + 1 < kPages) { setPage(static_cast<uint8_t>(mPage + 1), true); } }
    void prev() { if (mPage > 0) { setPage(static_cast<uint8_t>(mPage - 1), true); } }
    /// R1: only the 7-nights page answers (sleep <-> HRV).
    bool usesSelect() const { return mPage == kWeekPage; }
    void select();

private:
    using Text = touchgfx::TextAreaWithOneWildcard;
    using UC = touchgfx::Unicode::UnicodeChar;
    static constexpr uint8_t kParts = 4;
    static constexpr uint8_t kLabels = 7;
    static constexpr uint8_t kSegs = 6;
    static constexpr uint8_t kRows = 3;

    void initText(Text &t, UC *buf, touchgfx::TypedTextId id, int16_t x, int16_t y, int16_t w, int16_t h);
    void setText(Text &t, UC *buf, uint16_t size, const char *s, touchgfx::colortype c);
    void showText(Text &t, touchgfx::colortype c);
    void initRule(touchgfx::Line &l, touchgfx::PainterABGR2222 &p);
    void showRule(touchgfx::Line &l, int16_t y);
    void layoutRow(uint8_t first, uint8_t n, int16_t cx, int16_t y, bool huge = false);
    void showRing();
    void showRow(uint8_t i, int16_t y, const char *name, const char *unit);
    void setTitle(const char *s);
    void formatClock(UC *buf, uint16_t size, uint16_t minute);
    void hideAll();
    void pageSleep();
    void pageOvernight();
    void pageWeek();
    void pageRecovery();

    B2GEvent::SleepReport mR{};
    bool    mIs12h = false;
    bool    mWeekHrv = false;
    uint8_t mPage = 0;

    Title title;
    UC titleBuf[16]{};
    SideBarBig sideBar;
    touchgfx::Image icon;

    // The night on a 12-hour dial: a thin track, the stretches asleep
    touchgfx::Circle ringBg, ringSeg[kSegs];
    touchgfx::PainterABGR2222 pRingBg, pRingSeg;
    touchgfx::Box tick[2];

    // "7h 31m": big and unit pieces laid out side by side (two rows of two
    // on the overnight page)
    Text part[kParts];
    UC partBuf[kParts][8]{};
    bool partBig[kParts]{};

    Text sub, line2, note;
    UC subBuf[28]{}, line2Buf[28]{}, noteBuf[24]{};
    Text score, label;
    UC scoreBuf[8]{}, labelBuf[20]{};

    // OVERNIGHT: label on the left, value and unit on the right, and under
    // the last two how they compare
    Text rowLabel[kRows], rowValue[kRows], rowUnit[kRows], rowDelta[kRows];
    UC rowLabelBuf[kRows][8]{}, rowValueBuf[kRows][6]{}, rowUnitBuf[kRows][6]{}, rowDeltaBuf[kRows][20]{};

    touchgfx::Line rule[2];
    touchgfx::PainterABGR2222 pRule[2];

    ReportChart chart;
    Text lbl[kLabels];
    UC lblBuf[kLabels][4]{};

    touchgfx::Box selBox, barBg, barFg;
    Text selA, selB;
    UC selABuf[8]{}, selBBuf[8]{};
};

#endif // SLEEPREPORT_HPP
