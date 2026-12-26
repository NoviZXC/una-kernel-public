#include <gui/containers/SleepReport.hpp>
#include <images/BitmapDatabase.hpp>
#include <texts/TextKeysAndLanguages.hpp>

#include "gui/common/GuiConfig.hpp"

using namespace Gui::Config;

namespace {
constexpr uint8_t kCalibrated = 14;  // baseline nights before the score takes its colour
constexpr int16_t kRingR = 95;       // the night's ring (line centre)
constexpr float   kRingW = 9.0f;
constexpr int16_t kChartX = 36;
constexpr int16_t kChartW = 168;

const char *bandLabel(uint8_t s)
{
    if (s >= 75) { return "High"; }
    if (s >= 50) { return "Moderate"; }
    if (s >= 25) { return "Low"; }
    return "Very low";
}

unsigned roundX10(uint16_t v) { return (v + 5u) / 10u; }
} // namespace

SleepReport::SleepReport()
{
}

void SleepReport::initText(Text &t, UC *buf, touchgfx::TypedTextId id, int16_t x, int16_t y, int16_t w, int16_t h)
{
    t.setPosition(x, y, w, h);
    t.setLinespacing(0);
    t.setWildcard(buf);
    t.setTypedText(touchgfx::TypedText(id));
    t.setColor(Color::WHITE);
    t.setVisible(false);
    add(t);
}

void SleepReport::setText(Text &t, UC *buf, uint16_t size, const char *s, touchgfx::colortype c)
{
    touchgfx::Unicode::strncpy(buf, s, size);
    buf[size - 1] = 0;
    showText(t, c);
}

void SleepReport::showText(Text &t, touchgfx::colortype c)
{
    t.setColor(c);
    t.setVisible(true);
    t.invalidate();
}

void SleepReport::initRule(touchgfx::Line &l, touchgfx::PainterABGR2222 &p)
{
    // the rule between rows of the activity summaries
    l.setPosition(25, 0, 190, 3);
    p.setColor(Color::TEAL);
    l.setPainter(p);
    l.setStart(0, 0);
    l.setEnd(190, 0);
    l.setLineWidth(10);
    l.setLineEndingStyle(touchgfx::Line::ROUND_CAP_ENDING);
    l.setVisible(false);
    add(l);
}

void SleepReport::showRule(touchgfx::Line &l, int16_t y)
{
    l.setY(y);
    l.setVisible(true);
}

void SleepReport::setup()
{
    setPosition(0, 0, 240, 240);

    title.setXY(50, 0);
    title.initialize();
    add(title);

    sideBar.setXY(0, 47);
    sideBar.initialize();
    sideBar.setCount(kPages);
    add(sideBar);

    icon.setVisible(false);
    add(icon);

    for (uint8_t i = 0; i < kParts; i++) {
        initText(part[i], partBuf[i], T_TMP_SEMIBOLD_40, 0, 0, 240, 52);
    }
    initText(sub, subBuf, T_TMP_REGULAR_18, 0, 0, 240, 26);
    initText(line2, line2Buf, T_TMP_MEDIUM_18, 0, 0, 240, 26);
    initText(note, noteBuf, T_TMP_ITALIC_18, 0, 0, 240, 26);
    initText(score, scoreBuf, T_TMP_SEMIBOLD_60, 0, 34, 240, 80);
    initText(label, labelBuf, T_TMP_SEMIBOLD_20, 0, 104, 240, 28);

    auto ring = [this](touchgfx::Circle &c, touchgfx::PainterABGR2222 &p, float w) {
        c.setPosition(0, 0, 240, 240);
        c.setCenter(120, 120);
        c.setRadius(kRingR);
        c.setLineWidth(w);
        c.setCapPrecision(180);
        c.setPainter(p);
        c.setVisible(false);
        add(c);
    };
    pRingBg.setColor(Color::GRAY_DARK);
    pRingSeg.setColor(Color::TEAL);
    ring(ringBg, pRingBg, 3.0f);
    ringBg.setArc(0, 360);
    for (uint8_t i = 0; i < kSegs; i++) {
        ring(ringSeg[i], pRingSeg, kRingW);
    }
    // 12 and 6 o'clock, just inside the ring
    tick[0].setPosition(119, 33, 2, 6);
    tick[1].setPosition(119, 201, 2, 6);
    for (auto &t : tick) {
        t.setColor(Color::GRAY);
        t.setVisible(false);
        add(t);
    }

    for (uint8_t i = 0; i < kRows; i++) {
        initText(rowLabel[i], rowLabelBuf[i], T_TMP_MEDIUM_18_L, 40, 0, 90, 26);
        initText(rowValue[i], rowValueBuf[i], T_TMP_SEMIBOLD_25_R, 0, 0, 70, 34);
        initText(rowUnit[i], rowUnitBuf[i], T_TMP_MEDIUM_18_R, 150, 0, 50, 26);
        initText(rowDelta[i], rowDeltaBuf[i], T_TMP_REGULAR_18_R, 60, 0, 140, 26);
    }

    initRule(rule[0], pRule[0]);
    initRule(rule[1], pRule[1]);

    chart.setVisible(false);
    add(chart);
    for (uint8_t i = 0; i < kLabels; i++) {
        initText(lbl[i], lblBuf[i], T_TMP_MEDIUM_18, 0, 170, 24, 26);
    }

    selBox.setColor(Color::TEAL_DARK);
    selBox.setVisible(false);
    add(selBox);
    initText(selA, selABuf, T_TMP_MEDIUM_18, 62, 196, 66, 24);
    initText(selB, selBBuf, T_TMP_MEDIUM_18, 130, 196, 46, 24);
    touchgfx::Unicode::strncpy(selABuf, "SLEEP", 8);
    touchgfx::Unicode::strncpy(selBBuf, "HRV", 8);

    barBg.setPosition(50, 172, 140, 6);
    barBg.setColor(Color::GRAY_DARK);
    barBg.setVisible(false);
    add(barBg);
    barFg.setColor(Color::TEAL);
    barFg.setVisible(false);
    add(barFg);

    setVisible(false);
}

void SleepReport::show(const B2GEvent::SleepReport &r, bool is12h)
{
    mR = r;
    mIs12h = is12h;
    setPage(mPage);
}

void SleepReport::hideAll()
{
    touchgfx::Drawable *all[] = { &icon, &sub, &line2, &note, &score, &label, &ringBg,
                                  &tick[0], &tick[1], &rule[0], &rule[1], &chart,
                                  &selBox, &selA, &selB, &barBg, &barFg };
    for (auto *d : all) {
        d->setVisible(false);
    }
    for (uint8_t i = 0; i < kParts; i++) {
        part[i].setVisible(false);
    }
    for (uint8_t i = 0; i < kSegs; i++) {
        ringSeg[i].setVisible(false);
    }
    for (uint8_t i = 0; i < kRows; i++) {
        rowLabel[i].setVisible(false);
        rowValue[i].setVisible(false);
        rowUnit[i].setVisible(false);
        rowDelta[i].setVisible(false);
    }
    title.setVisible(true);
    sideBar.setVisible(true);
    for (uint8_t i = 0; i < kLabels; i++) {
        lbl[i].setVisible(false);
    }
}

void SleepReport::setPage(uint8_t page, bool animate)
{
    mPage = page;
    hideAll();
    if (animate) {
        sideBar.animateToId(page, kMenuAnimationSteps);
    } else {
        sideBar.setActiveId(page);
    }
    switch (page) {
    case 0:  pageSleep(); break;
    case 1:  pageOvernight(); break;
    case 2:  pageWeek(); break;
    default: pageRecovery(); break;
    }
    invalidate();
}

void SleepReport::select()
{
    if (mPage == kWeekPage) {
        mWeekHrv = !mWeekHrv;
        setPage(mPage);
    }
}

// ---------------------------------------------------------------------------
// Pieces
// ---------------------------------------------------------------------------

void SleepReport::setTitle(const char *s)
{
    touchgfx::Unicode::strncpy(titleBuf, s, 16);
    title.set(titleBuf);
}

void SleepReport::layoutRow(uint8_t first, uint8_t n, int16_t cx, int16_t y, bool huge)
{
    // Big numbers and small units side by side, centred as a whole on cx.
    // The units sit on the numbers' baseline (21 px lower in their box).
    int16_t w[kParts]{};
    int16_t total = 0;
    for (uint8_t i = first; i < first + n; i++) {
        part[i].setTypedText(touchgfx::TypedText(partBig[i] ? (huge ? T_TMP_SEMIBOLD_60 : T_TMP_SEMIBOLD_40) : T_TMP_MEDIUM_18));
        part[i].setColor(Color::WHITE);
        w[i] = static_cast<int16_t>(part[i].getTextWidth() + (partBig[i] ? 2 : 8));
        total = static_cast<int16_t>(total + w[i]);
    }
    int16_t x = static_cast<int16_t>(cx - total / 2);
    for (uint8_t i = first; i < first + n; i++) {
        part[i].setPosition(static_cast<int16_t>(partBig[i] ? x : x + 2), static_cast<int16_t>(partBig[i] ? y : y + (huge ? 37 : 21)),
                            static_cast<int16_t>(partBig[i] ? w[i] : w[i] - 2), partBig[i] ? (huge ? 80 : 52) : 26);
        part[i].setVisible(true);
        part[i].invalidate();
        x = static_cast<int16_t>(x + w[i]);
    }
}

void SleepReport::formatClock(UC *buf, uint16_t size, uint16_t m)
{
    const unsigned h = (m / 60u) % 24u, mm = m % 60u;
    if (mIs12h) {
        touchgfx::Unicode::snprintf(buf, size, h < 12 ? "%u:%02ua" : "%u:%02up",
                                    (h % 12u) ? h % 12u : 12u, mm);
    } else {
        touchgfx::Unicode::snprintf(buf, size, "%02u:%02u", h, mm);
    }
}

// ---------------------------------------------------------------------------
// Pages
// ---------------------------------------------------------------------------

void SleepReport::showRing()
{
    // One turn of the dial is 12 h, so a minute is half a degree and the
    // ring starts where the hour hand stood on falling asleep.
    const uint16_t span = static_cast<uint16_t>((mR.wakeMinute + 1440u - mR.onsetMinute) % 1440u);
    const float a0 = static_cast<float>(mR.onsetMinute % 720u) / 2.0f;
    float len = static_cast<float>(span) / 2.0f;
    if (len > 352.0f) { len = 352.0f; }   // a night over 12 h still shows its two ends
    ringBg.setVisible(true);
    for (auto &t : tick) {
        t.setVisible(true);
    }
    const uint8_t n = B2GEvent::SleepReport::kBand;
    uint8_t used = 0;
    if (!mR.hasDetail) {
        ringSeg[used++].setArc(a0, a0 + len);
    } else {
        int16_t start = -1;
        for (uint8_t i = 0; i <= n && used < kSegs; i++) {
            const bool asleep = i < n && (mR.band[i] & 3u) == 1u;
            if (asleep && start < 0) {
                start = i;
            } else if (!asleep && start >= 0) {
                // the last arc takes whatever is left of the night
                const uint8_t end = (used + 1 == kSegs) ? n : i;
                float s = a0 + len * start / n, e = a0 + len * end / n;
                if (start > 0) { s += 1.5f; }       // keep a short waking visible
                if (end < n) { e -= 1.5f; }
                if (e > s) {
                    ringSeg[used++].setArc(s, e);
                }
                start = -1;
            }
        }
    }
    for (uint8_t i = 0; i < used; i++) {
        ringSeg[i].setVisible(true);
    }
}

void SleepReport::pageSleep()
{
    // The one page without a Title: the ring is the picture, as on the
    // charging screen.
    title.setVisible(false);
    sideBar.setVisible(false);
    showRing();
    icon.setBitmap(touchgfx::Bitmap(BITMAP_TOPMENU_SLEEPSMALL_ID));
    icon.setXY(105, 44);
    icon.setVisible(true);

    touchgfx::Unicode::snprintf(partBuf[0], 8, "%u", static_cast<unsigned>(mR.asleepMin / 60u));
    touchgfx::Unicode::strncpy(partBuf[1], "h", 8);
    touchgfx::Unicode::snprintf(partBuf[2], 8, "%02u", static_cast<unsigned>(mR.asleepMin % 60u));
    touchgfx::Unicode::strncpy(partBuf[3], "m", 8);
    partBig[0] = true; partBig[1] = false; partBig[2] = true; partBig[3] = false;
    layoutRow(0, 4, 122, 62, true);

    // against the usual night
    sub.setTypedText(touchgfx::TypedText(T_TMP_REGULAR_18));
    sub.setY(134);
    if (mR.baseAsleepMin == 0) {
        setText(sub, subBuf, 28, "first night", Color::TEAL);
    } else {
        const int d = static_cast<int>(mR.asleepMin) - static_cast<int>(mR.baseAsleepMin);
        const unsigned a = static_cast<unsigned>(d >= 0 ? d : -d);
        if (a < 5u) {
            touchgfx::Unicode::strncpy(subBuf, "your average", 28);
        } else if (a < 60u) {
            touchgfx::Unicode::snprintf(subBuf, 28, d > 0 ? "+%u min vs avg" : "-%u min vs avg", a);
        } else {
            touchgfx::Unicode::snprintf(subBuf, 28, d > 0 ? "+%uh %02um vs avg" : "-%uh %02um vs avg",
                                        a / 60u, a % 60u);
        }
        showText(sub, Color::TEAL);
    }

    UC a[8], b[8];
    formatClock(a, 8, mR.onsetMinute);
    formatClock(b, 8, mR.wakeMinute);
    touchgfx::Unicode::snprintf(line2Buf, 28, "%s - %s", a, b);
    line2.setY(158);
    showText(line2, Color::GRAY);
}

void SleepReport::showRow(uint8_t i, int16_t y, const char *name, const char *unit)
{
    // value and unit end together at the right edge, whatever the unit
    rowLabel[i].setY(static_cast<int16_t>(y + 6));
    setText(rowLabel[i], rowLabelBuf[i], 8, name, Color::WHITE);
    rowUnit[i].setY(static_cast<int16_t>(y + 6));
    setText(rowUnit[i], rowUnitBuf[i], 6, unit, Color::WHITE);
    const int16_t right = static_cast<int16_t>(200 - rowUnit[i].getTextWidth() - 5);
    rowValue[i].setPosition(static_cast<int16_t>(right - 70), y, 70, 34);
    showText(rowValue[i], Color::WHITE);
    if (rowDeltaBuf[i][0] != 0) {
        rowDelta[i].setY(static_cast<int16_t>(y + 30));
        showText(rowDelta[i], Color::TEAL);
    }
}

void SleepReport::pageOvernight()
{
    setTitle("OVERNIGHT");
    for (uint8_t i = 0; i < kRows; i++) {
        rowDeltaBuf[i][0] = 0;
    }

    // awake between falling asleep and getting up (kept in RAM)
    if (mR.hasDetail) {
        touchgfx::Unicode::snprintf(rowValueBuf[0], 6, "%u", static_cast<unsigned>(mR.awakeMin));
    } else {
        touchgfx::Unicode::strncpy(rowValueBuf[0], "--", 6);
    }
    showRow(0, 46, "AWAKE", "min");
    showRule(rule[0], 83);

    // lowest half hour of heart rate
    if (mR.nightHrX10) {
        touchgfx::Unicode::snprintf(rowValueBuf[1], 6, "%u", roundX10(mR.nightHrX10));
    } else {
        touchgfx::Unicode::strncpy(rowValueBuf[1], "--", 6);
    }
    if (!mR.nightHrX10) {
        touchgfx::Unicode::strncpy(rowDeltaBuf[1], "no readings", 20);
    } else if (!mR.baseHrX10) {
        touchgfx::Unicode::strncpy(rowDeltaBuf[1], "first night", 20);
    } else {
        const int d = static_cast<int>(roundX10(mR.nightHrX10)) - static_cast<int>(roundX10(mR.baseHrX10));
        touchgfx::Unicode::snprintf(rowDeltaBuf[1], 20, d > 0 ? "+%u vs avg" : (d < 0 ? "-%u vs avg" : "same as avg"),
                                    static_cast<unsigned>(d >= 0 ? d : -d));
    }
    showRow(1, 87, "LOW HR", "bpm");
    showRule(rule[1], 144);

    // night HRV, still experimental
    if (mR.rmssdX10) {
        touchgfx::Unicode::snprintf(rowValueBuf[2], 6, "%u", roundX10(mR.rmssdX10));
    } else {
        touchgfx::Unicode::strncpy(rowValueBuf[2], "--", 6);
    }
    if (!mR.rmssdX10) {
        touchgfx::Unicode::strncpy(rowDeltaBuf[2], "few readings", 20);
    } else if (!mR.baseRmssdX10) {
        touchgfx::Unicode::strncpy(rowDeltaBuf[2], "first night", 20);
    } else {
        const int d = mR.hrvDeltaPct;
        const UC pct[2] = { '%', 0 };
        touchgfx::Unicode::snprintf(rowDeltaBuf[2], 20, d >= 0 ? "+%u%s vs avg" : "-%u%s vs avg",
                                    static_cast<unsigned>(d >= 0 ? d : -d), pct);
    }
    showRow(2, 148, "HRV", "ms");
    note.setTypedText(touchgfx::TypedText(T_TMP_ITALIC_18_L));
    note.setPosition(40, 178, 60, 26);
    setText(note, noteBuf, 24, "beta", Color::YELLOW_DARK);
}

void SleepReport::pageWeek()
{
    setTitle("7 NIGHTS");
    const uint8_t *v = mWeekHrv ? mR.nightsMs : mR.nightsSleep5;
    unsigned sum = 0, n = 0;
    for (uint8_t i = 0; i < B2GEvent::SleepReport::kNights; i++) {
        if (v[i] != 0) { sum += v[i]; n++; }
    }
    const unsigned avg = n ? (sum + n / 2u) / n : 0u;

    sub.setTypedText(touchgfx::TypedText(T_TMP_REGULAR_18));
    sub.setY(82);
    if (mWeekHrv) {
        if (avg) {
            touchgfx::Unicode::snprintf(partBuf[0], 8, "%u", avg);
        } else {
            touchgfx::Unicode::strncpy(partBuf[0], "--", 8);
        }
        touchgfx::Unicode::strncpy(partBuf[1], "ms", 8);
        partBig[0] = true; partBig[1] = false;
        layoutRow(0, 2, 120, 36);
        setText(sub, subBuf, 28, "avg HRV - beta", Color::TEAL);
    } else {
        const unsigned m = avg * 5u;
        touchgfx::Unicode::snprintf(partBuf[0], 8, "%u", m / 60u);
        touchgfx::Unicode::strncpy(partBuf[1], "h", 8);
        touchgfx::Unicode::snprintf(partBuf[2], 8, "%02u", m % 60u);
        touchgfx::Unicode::strncpy(partBuf[3], "m", 8);
        partBig[0] = true; partBig[1] = false; partBig[2] = true; partBig[3] = false;
        layoutRow(0, 4, 120, 36);
        setText(sub, subBuf, 28, "avg sleep", Color::TEAL);
    }

    chart.setPosition(kChartX, 110, kChartW, 58);
    chart.setNights(v, B2GEvent::SleepReport::kNights, static_cast<uint8_t>(avg > 255u ? 255u : avg));
    chart.setVisible(true);
    static const char kDay[7] = { 'S', 'M', 'T', 'W', 'T', 'F', 'S' };
    for (uint8_t i = 0; i < 7; i++) {
        const uint8_t wd = static_cast<uint8_t>((mR.weekday + 7u - (6u - i)) % 7u);
        lblBuf[i][0] = static_cast<UC>(kDay[wd]);
        lblBuf[i][1] = 0;
        lbl[i].setX(static_cast<int16_t>(kChartX + chart.slotX(i, 7) - 12));
        showText(lbl[i], i == 6 ? Color::WHITE : Color::GRAY);
    }

    // what R1 switches, as on the glance details
    selBox.setPosition(mWeekHrv ? selB.getX() : selA.getX(), 196, mWeekHrv ? selB.getWidth() : selA.getWidth(), 24);
    selBox.setVisible(true);
    showText(selA, mWeekHrv ? Color::GRAY : Color::WHITE);
    showText(selB, mWeekHrv ? Color::WHITE : Color::GRAY);
}

void SleepReport::pageRecovery()
{
    setTitle("RECOVERY");
    note.setTypedText(touchgfx::TypedText(T_TMP_ITALIC_18));
    note.setX(0);
    note.setWidth(240);
    const bool none = mR.score == B2GEvent::SleepReport::kNoScore;
    const bool calibrated = mR.baseNights >= kCalibrated;
    if (none) {
        touchgfx::Unicode::strncpy(scoreBuf, "--", 8);
        showText(score, Color::GRAY);
        setText(label, labelBuf, 20, mR.baseNights < 3 ? "Learning you" : "Too few readings", Color::WHITE);
    } else {
        touchgfx::Unicode::snprintf(scoreBuf, 8, "%u", static_cast<unsigned>(mR.score));
        showText(score, calibrated ? Color::WHITE : Color::GRAY);
        setText(label, labelBuf, 20, bandLabel(mR.score), Color::WHITE);
    }
    showRule(rule[0], 135);

    line2.setY(141);
    if (calibrated) {
        setText(line2, line2Buf, 28, "sleep, HR and HRV", Color::WHITE);
        note.setY(166);
    } else {
        // how far the baseline is: 3 nights for a first score, 14 to trust it
        const unsigned goal = mR.baseNights < 3 ? 3u : kCalibrated;
        touchgfx::Unicode::snprintf(line2Buf, 28, "%u of %u nights", static_cast<unsigned>(mR.baseNights), goal);
        showText(line2, Color::WHITE);
        barBg.setVisible(true);
        barFg.setPosition(50, 172, static_cast<int16_t>(140u * mR.baseNights / goal), 6);
        barFg.setVisible(mR.baseNights > 0);
        note.setY(183);
    }
    setText(note, noteBuf, 24, "beta", Color::YELLOW_DARK);
}
