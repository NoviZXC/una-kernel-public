#include <gui/glances_screen/GlancesView.hpp>

namespace {
constexpr uint16_t kSubSize = 24;

// "1,152"
void formatThousands(touchgfx::Unicode::UnicodeChar *buf, uint16_t size, uint32_t v)
{
    if (v >= 1000u) {
        touchgfx::Unicode::snprintf(buf, size, "%u,%03u", static_cast<unsigned>(v / 1000u),
                                    static_cast<unsigned>(v % 1000u));
    } else {
        touchgfx::Unicode::snprintf(buf, size, "%u", static_cast<unsigned>(v));
    }
}
} // namespace

GlancesView::GlancesView()
{

}

void GlancesView::setupScreen()
{
    GlancesViewBase::setupScreen();

    title.set(T_TEXT_GLANCES_UC);

    // Glance details, hidden until R1 on a glance that has one.
    using namespace Gui::Config;
    auto setupText = [this](touchgfx::TextAreaWithOneWildcard &t, touchgfx::Unicode::UnicodeChar *buf,
                            TypedTextId id, int16_t x, int16_t y, int16_t w, int16_t h,
                            touchgfx::colortype c) {
        t.setPosition(x, y, w, h);
        t.setColor(c);
        t.setLinespacing(0);
        t.setWildcard(buf);
        t.setTypedText(touchgfx::TypedText(id));
        t.setVisible(false);
        add(t);
    };
    // "68 avg": the number ends at x = 140, the unit starts at 144. The
    // number sits low enough that its digits clear the title's underline.
    setupText(hrValue, hrValueBuf, T_TMP_SEMIBOLD_40_R, 20, 36, 120, 52, Color::WHITE);
    setupText(hrAvg, hrAvgBuf, T_TMP_REGULAR_18_L, 144, 56, 70, 26, Color::GRAY);
    setupText(hrSub, hrSubBuf, T_TMP_REGULAR_18, 20, 81, 200, 26, Color::TEAL);

    hrChart.setPosition(kChartX, 104, 204, 66);
    hrChart.setVisible(false);
    add(hrChart);

    gChart.setPosition(kChartX, 104, 204, 66);
    gChart.setVisible(false);
    add(gChart);

    // Battery scale, left of its chart (digits only: Medium 10).
    setupText(scaleTop, scaleTopBuf, T_TMP_MEDIUM_10_R, 4, 100, 31, 14, Color::GRAY);
    setupText(scaleBot, scaleBotBuf, T_TMP_MEDIUM_10_R, 4, 162, 31, 14, Color::GRAY);

    for (uint8_t i = 0; i < kHourLabels; i++) {
        setupText(hrHour[i], hrHourBuf[i], T_TMP_REGULAR_18, 0, 172, 44, 24, Color::GRAY);
    }

    hrScaleBox.setPosition(72, 198, 46, 24);
    hrScaleBox.setColor(Color::TEAL_DARK);
    hrScaleBox.setVisible(false);
    add(hrScaleBox);
    setupText(hrScale4, hrScale4Buf, T_TMP_MEDIUM_18, 72, 198, 46, 24, Color::GRAY);
    setupText(hrScale12, hrScale12Buf, T_TMP_MEDIUM_18, 122, 198, 46, 24, Color::GRAY);
    setupText(note, noteBuf, T_TMP_REGULAR_18, 40, 198, 160, 24, Color::YELLOW_DARK);

    hrButtons.setXY(0, 47);
    hrButtons.initialize();
    hrButtons.setL1(Buttons::NONE);
    hrButtons.setL2(Buttons::NONE);
    hrButtons.setR1(Buttons::AMBER);
    hrButtons.setR2(Buttons::WHITE);
    hrButtons.setVisible(false);
    add(hrButtons);

    report.setup();
    add(report);
    if (presenter->takeOpenSleepReport()) {
        openReport();
    }
}

void GlancesView::openReport()
{
    mReportOpen = true;
    mReportAsked = true;
    mCounter = Gui::Config::kGlanceScreenTimeout;
    presenter->requestSleepReport();
}

void GlancesView::closeReport()
{
    mReportOpen = false;
    mReportAsked = false;
    report.setVisible(false);
    hrButtons.setVisible(false);
    title.setVisible(true);
    title.set(T_TEXT_GLANCES_UC);
    menu.setVisible(true);
    __background.invalidate();
}

void GlancesView::showSleepReport(const B2GEvent::SleepReport &evt)
{
    if (!mReportAsked) {
        return;
    }
    mReportAsked = false;
    if (!evt.valid) {
        // No night in the history yet: the Sleep HRV glance's own detail.
        mReportOpen = false;
        openDetail(Kind::SLEEP_HRV);
        return;
    }
    menu.setVisible(false);
    title.setVisible(false);
    report.setPage(0);
    report.show(evt, presenter->is12Hour());
    report.setVisible(true);
    // the side bar takes the place of the L1/L2 hints, as in the summaries
    hrButtons.setL1(Buttons::NONE);
    hrButtons.setL2(Buttons::NONE);
    hrButtons.setR1(report.usesSelect() ? Buttons::AMBER : Buttons::NONE);
    hrButtons.setR2(Buttons::WHITE);
    hrButtons.setVisible(true);
    __background.invalidate();
}

void GlancesView::setHrVisible(bool on)
{
    const bool hr = on && mDetail == Kind::HEART_RATE;
    const bool batt = on && mDetail == Kind::BATTERY;
    const bool hrv = on && mDetail == Kind::SLEEP_HRV;
    hrValue.setVisible(on);
    hrAvg.setVisible(on);
    hrSub.setVisible(on);
    hrChart.setVisible(hr);
    gChart.setVisible(on && !hr);
    scaleTop.setVisible(batt);
    scaleBot.setVisible(batt);
    for (uint8_t i = 0; i < kHourLabels; i++) {
        hrHour[i].setVisible(false);
    }
    hrScaleBox.setVisible(on && !hrv);
    hrScale4.setVisible(on && !hrv);
    hrScale12.setVisible(on && !hrv);
    note.setVisible(hrv);
    hrButtons.setL1(Buttons::NONE);
    hrButtons.setL2(Buttons::NONE);
    hrButtons.setR1(hrv ? Buttons::NONE : Buttons::AMBER);
    hrButtons.setVisible(on);
}

void GlancesView::setChips(const char *left, const char *right, bool leftOn)
{
    using namespace Gui::Config;
    touchgfx::Unicode::strncpy(hrScale4Buf, left, 6);
    touchgfx::Unicode::strncpy(hrScale12Buf, right, 6);
    hrScaleBox.invalidate();
    hrScaleBox.setX(leftOn ? 72 : 122);
    hrScaleBox.invalidate();
    hrScale4.setColor(leftOn ? Color::WHITE : Color::GRAY);
    hrScale12.setColor(leftOn ? Color::GRAY : Color::WHITE);
    hrScale4.invalidate();
    hrScale12.invalidate();
}

void GlancesView::openHrDetail()
{
    openDetail(Kind::HEART_RATE);
}

void GlancesView::openDetail(Kind kind)
{
    mDetail = kind;
    mHrOpen = true;
    menu.setVisible(false);
    touchgfx::Unicode::strncpy(hrValueBuf, "--", kTextSize);
    hrSubBuf[0] = 0;
    hrValue.setTypedText(touchgfx::TypedText(T_TMP_SEMIBOLD_40_R));
    hrValue.setY(36);
    switch (kind) {
    case Kind::HEART_RATE: touchgfx::Unicode::strncpy(hrAvgBuf, "avg", 8); break;
    case Kind::STEPS:      touchgfx::Unicode::strncpy(hrAvgBuf, "steps", 8); break;
    case Kind::ACTIVITY:   touchgfx::Unicode::strncpy(hrAvgBuf, "min", 8); break;
    case Kind::BATTERY:    touchgfx::Unicode::strncpy(hrAvgBuf, "%", 8); break;
    case Kind::SLEEP_HRV:  touchgfx::Unicode::strncpy(hrAvgBuf, "ms", 8); break;
    default: break;
    }
    // The chart's place: the battery one leaves room for its scale.
    gChart.invalidate();
    if (kind == Kind::BATTERY) {
        gChart.setPosition(38, 104, 184, 66);
    } else {
        gChart.setPosition(kChartX, 104, 204, 66);
    }
    setHrVisible(true);
    if (kind == Kind::HEART_RATE) {
        setHrScale(mHrMinutes);
    } else {
        setView(kind == Kind::SLEEP_HRV ? 0 : 1);
    }
    __background.invalidate();
}

void GlancesView::closeHrDetail()
{
    mHrOpen = false;
    setHrVisible(false);
    mDetail = Kind::NONE;
    title.set(T_TEXT_GLANCES_UC);
    menu.setVisible(true);
    __background.invalidate();
}

void GlancesView::setHrScale(uint16_t minutes)
{
    mHrMinutes = minutes;
    const bool oneHour = (minutes == 60);
    touchgfx::Unicode::strncpy(hrTitleBuf, oneHour ? "LAST HOUR" : "LAST 4 HOURS", 16);
    title.set(hrTitleBuf);
    title.invalidate();
    setChips("1 H", "4 H", oneHour);
    mHrRefresh = 0;
    presenter->requestHrHistory(minutes);
}

void GlancesView::setView(uint8_t view)
{
    mView = view;
    const char *t = "";
    switch (mDetail) {
    case Kind::STEPS:
    case Kind::ACTIVITY:
        // view 1 = today by hour (left chip), view 0 = last 4 h
        t = view ? "TODAY" : "LAST 4 HOURS";
        setChips("DAY", "4 H", view == 1);
        break;
    case Kind::BATTERY:
        t = view ? "LAST 24 H" : "LAST 12 H";
        setChips("12 H", "24 H", view == 0);
        break;
    case Kind::SLEEP_HRV:
        t = "LAST NIGHT";
        touchgfx::Unicode::strncpy(noteBuf, "experimental", 16);
        note.invalidate();
        break;
    default:
        break;
    }
    touchgfx::Unicode::strncpy(hrTitleBuf, t, 16);
    title.set(hrTitleBuf);
    title.invalidate();
    mHrRefresh = 0;
    requestDetail();
}

void GlancesView::requestDetail()
{
    switch (mDetail) {
    case Kind::HEART_RATE: presenter->requestHrHistory(mHrMinutes); break;
    case Kind::STEPS:      presenter->requestTrend(G2BEvent::TREND_STEPS, mView); break;
    case Kind::ACTIVITY:   presenter->requestTrend(G2BEvent::TREND_ACTIVITY, mView); break;
    case Kind::BATTERY:    presenter->requestTrend(G2BEvent::TREND_BATTERY, mView); break;
    case Kind::SLEEP_HRV:  presenter->requestSleepHrv(true); break;
    default: break;
    }
}

void GlancesView::formatHour(touchgfx::Unicode::UnicodeChar *buf, uint8_t hr)
{
    if (presenter->is12Hour()) {
        touchgfx::Unicode::snprintf(buf, 6, hr < 12 ? "%ua" : "%up",
                                    (hr % 12) ? static_cast<unsigned>(hr % 12) : 12u);
    } else {
        touchgfx::Unicode::snprintf(buf, 6, "%uh", static_cast<unsigned>(hr));
    }
}

template <class Chart>
void GlancesView::placeHourLabels(const Chart &chart, int16_t chartX)
{
    // Hour labels under the dotted hour lines; one too close to the edge of
    // the round screen, or to the previous label, is left out.
    int16_t lastRight = -100;
    uint8_t used = 0;
    for (uint8_t i = 0; i < chart.hourCount() && used < kHourLabels; i++) {
        const int16_t cx = static_cast<int16_t>(chartX + chart.hourX(i));
        const int16_t x = static_cast<int16_t>(cx - 22);
        if (x < 6 || x + 44 > 234 || x < lastRight) {
            continue;
        }
        formatHour(hrHourBuf[used], chart.hour(i));
        hrHour[used].invalidate();
        hrHour[used].setX(x);
        hrHour[used].setVisible(true);
        hrHour[used].invalidate();
        lastRight = static_cast<int16_t>(x + 40);
        used++;
    }
    for (uint8_t i = used; i < kHourLabels; i++) {
        hrHour[i].invalidate();
        hrHour[i].setVisible(false);
    }
}

void GlancesView::showHrHistory(const B2GEvent::HrHistory &evt)
{
    if (!mHrOpen || mDetail != Kind::HEART_RATE || evt.minutes != mHrMinutes) {
        return;
    }
    hrChart.setData(evt);
    if (hrChart.hasData()) {
        touchgfx::Unicode::snprintf(hrValueBuf, kTextSize, "%u", static_cast<unsigned>(evt.avg));
        touchgfx::Unicode::snprintf(hrSubBuf, kSubSize, "low %u   high %u",
                                    static_cast<unsigned>(evt.lo), static_cast<unsigned>(evt.hi));
    } else {
        touchgfx::Unicode::strncpy(hrValueBuf, "--", kTextSize);
        touchgfx::Unicode::strncpy(hrSubBuf, "No readings", kSubSize);
    }
    placeHourLabels(hrChart, kChartX);
    hrValue.invalidate();
    hrSub.invalidate();
}

void GlancesView::showTrendBars(const B2GEvent::TrendBars &evt)
{
    const Kind want = evt.kind == G2BEvent::TREND_STEPS ? Kind::STEPS : Kind::ACTIVITY;
    if (!mHrOpen || mDetail != want || evt.view != mView) {
        return;
    }
    constexpr uint8_t kN = B2GEvent::TrendBars::kBars;
    const bool today = (evt.view == 1);
    gChart.setBars(evt.v, kN, evt.firstMinute, today ? 60 : 10, evt.nowBar, today ? 6 : 1);

    // Four digits and a comma in the 40 px font run into the unit and the
    // title line: step counts of 1,000 and up use the 35 px font.
    const bool wide = (want == Kind::STEPS && evt.total >= 1000u);
    hrValue.invalidate();
    hrValue.setTypedText(touchgfx::TypedText(wide ? T_TMP_SEMIBOLD_35_R : T_TMP_SEMIBOLD_40_R));
    hrValue.setY(wide ? 40 : 36);
    if (!evt.recorded && !today) {
        touchgfx::Unicode::strncpy(hrValueBuf, "--", kTextSize);
    } else if (want == Kind::STEPS) {
        formatThousands(hrValueBuf, kTextSize, evt.total);
    } else {
        touchgfx::Unicode::snprintf(hrValueBuf, kTextSize, "%u", static_cast<unsigned>(evt.total));
    }

    if (!evt.recorded) {
        touchgfx::Unicode::strncpy(hrSubBuf, "no log yet", kSubSize);
    } else if (today) {
        uint8_t best = 0;
        for (uint8_t i = 1; i < kN; i++) {
            if (evt.v[i] > evt.v[best]) { best = i; }
        }
        touchgfx::Unicode::UnicodeChar h[6];
        formatHour(h, best);
        if (want == Kind::STEPS) {
            touchgfx::Unicode::UnicodeChar n[10];
            formatThousands(n, 10, evt.v[best]);
            touchgfx::Unicode::snprintf(hrSubBuf, kSubSize, "busiest %s  %s", h, n);
        } else {
            touchgfx::Unicode::snprintf(hrSubBuf, kSubSize, "most at %s  %u min", h,
                                        static_cast<unsigned>(evt.v[best]));
        }
    } else if (want == Kind::STEPS) {
        touchgfx::Unicode::UnicodeChar n[10];
        formatThousands(n, 10, (evt.total + 2) / 4);
        touchgfx::Unicode::snprintf(hrSubBuf, kSubSize, "%s per hour", n);
    } else {
        touchgfx::Unicode::strncpy(hrSubBuf, "active minutes", kSubSize);
    }
    placeHourLabels(gChart, gChart.getX());
    hrValue.invalidate();
    hrSub.invalidate();
}

void GlancesView::showBattHistory(const B2GEvent::BattHistory &evt)
{
    if (!mHrOpen || mDetail != Kind::BATTERY || evt.view != mView) {
        return;
    }
    gChart.setBattery(evt.pct, evt.flags, B2GEvent::BattHistory::kPoints, evt.firstMinute,
                      evt.stepMinutes, evt.view ? 6 : 3);
    touchgfx::Unicode::snprintf(hrValueBuf, kTextSize, "%u", static_cast<unsigned>(evt.now));
    if (evt.ratePerHourX10 > 0) {
        const touchgfx::Unicode::UnicodeChar pct[2] = { '%', 0 };
        touchgfx::Unicode::snprintf(hrSubBuf, kSubSize, "-%u.%u%s per hour",
                                    static_cast<unsigned>(evt.ratePerHourX10 / 10),
                                    static_cast<unsigned>(evt.ratePerHourX10 % 10), pct);
    } else {
        touchgfx::Unicode::strncpy(hrSubBuf, "rate after 2 h", kSubSize);
    }
    touchgfx::Unicode::snprintf(scaleTopBuf, 4, "%u", static_cast<unsigned>(gChart.scaleMax()));
    touchgfx::Unicode::snprintf(scaleBotBuf, 4, "%u", static_cast<unsigned>(gChart.scaleMin()));
    scaleTop.invalidate();
    scaleBot.invalidate();
    placeHourLabels(gChart, gChart.getX());
    hrValue.invalidate();
    hrSub.invalidate();
}

void GlancesView::showSleepHrv(const B2GEvent::SleepHrv &evt)
{
    // The glance in the list shows the night value; the detail the slots.
    menu.setSleepHrv(evt.nightMsX10, evt.valid, evt.asleepMin);
    if (!mHrOpen || mDetail != Kind::SLEEP_HRV || !evt.withHistory) {
        return;
    }
    const uint8_t night = static_cast<uint8_t>(evt.nightMsX10 ? (evt.nightMsX10 + 5) / 10 : 0);
    gChart.setHrv(evt.slot, B2GEvent::SleepHrv::kSlots, evt.firstMinute, 20, night);
    if (night) {
        touchgfx::Unicode::snprintf(hrValueBuf, kTextSize, "%u", static_cast<unsigned>(night));
    } else {
        touchgfx::Unicode::strncpy(hrValueBuf, "--", kTextSize);
    }
    if (evt.weekNights > 0) {
        touchgfx::Unicode::snprintf(hrSubBuf, kSubSize, "%u-night avg %u",
                                    static_cast<unsigned>(evt.weekNights),
                                    static_cast<unsigned>((evt.weekMsX10 + 5) / 10));
    } else if (evt.valid > 0) {
        touchgfx::Unicode::snprintf(hrSubBuf, kSubSize, "%u readings", static_cast<unsigned>(evt.valid));
    } else {
        touchgfx::Unicode::strncpy(hrSubBuf, "no readings yet", kSubSize);
    }
    placeHourLabels(gChart, gChart.getX());
    hrValue.invalidate();
    hrSub.invalidate();
}

void GlancesView::tearDownScreen()
{
    GlancesViewBase::tearDownScreen();
}

void GlancesView::selectGlance(uint32_t id)
{
    menu.selectGlance(id);
}

uint32_t GlancesView::getSelectedGlance()
{
    return menu.getGlanceToRemember();
}

void GlancesView::updAppList(const App::GlanceListRef &list)
{
    menu.updAppList(list);
}

void GlancesView::setUtilityApps(const std::shared_ptr<std::vector<App::Item>> &apps)
{
    menu.setUtilityApps(apps);
}

void GlancesView::showKeptList(const App::GlanceListRef &list)
{
    menu.updAppList(list);
}

void GlancesView::setNotifications(uint32_t count, const std::shared_ptr<PhoneNotification> &latest)
{
    menu.setNotifications(count, latest);
}

void GlancesView::handleKeyEvent(uint8_t key)
{
    if (mReportOpen) {
        mCounter = Gui::Config::kGlanceScreenTimeout;
        if (key == Gui::Config::Button::L1) {
            report.prev();
        } else if (key == Gui::Config::Button::L2) {
            report.next();
        } else if (key == Gui::Config::Button::R1) {
            report.select();
        } else if (key == Gui::Config::Button::R2) {
            closeReport();
            return;
        }
        hrButtons.setR1(report.usesSelect() ? Buttons::AMBER : Buttons::NONE);
        hrButtons.invalidate();
        return;
    }
    if (mHrOpen) {
        mCounter = Gui::Config::kGlanceScreenTimeout;
        if (key == Gui::Config::Button::R1) {
            if (mDetail == Kind::HEART_RATE) {
                setHrScale(mHrMinutes == 60 ? 240 : 60);
            } else if (mDetail != Kind::SLEEP_HRV) {
                setView(mView ? 0 : 1);
            }
        }
        if (key == Gui::Config::Button::R2) {
            closeHrDetail();
        }
        return;
    }

    if (key == Gui::Config::Button::L1) {
        mCounter = Gui::Config::kGlanceScreenTimeout;
        menu.selectPrev();
    }

    if (key == Gui::Config::Button::L2) {
        mCounter = Gui::Config::kGlanceScreenTimeout;
        menu.selectNext();
    }

    if (key == Gui::Config::Button::R1) {
        const Kind kind = menu.selectedKind();
        if (kind == Kind::NOTIFICATION) {
            application().gotoPhoneNotificationListScreenNoTransition();
        } else if (kind == Kind::SLEEP_HRV) {
            openReport();
            return;
        } else if (kind == Kind::APP) {
            mCounter = Gui::Config::kGlanceScreenTimeout;
            presenter->appStart(menu.selectedAppPid());
            return;
        } else if (kind != Kind::NONE) {
            mCounter = Gui::Config::kGlanceScreenTimeout;
            openDetail(kind);
            return;
        }
        menu.selectNextLastActivity();
    }

    if (key == Gui::Config::Button::R2) {
        application().gotoHomeScreenNoTransition();
    }
}

void GlancesView::handleTickEvent()
{
    menu.tickScrollFx();

    // A list that came in during a scroll, now that the wheel has settled.
    menu.applyPendingList();

    if (mCounter > 0) {
        mCounter--;
    }
    if (mCounter == 0) {
        application().gotoHomeScreenNoTransition();
    }

    if (mHrOpen && ++mHrRefresh >= kHrRefreshTicks) {
        mHrRefresh = 0;
        requestDetail();
    }

    if (mGlanceUpdCounter % GUI_CONFIG_MS_2_TICKS(1000) == 0) {
        presenter->requestGlanceList();
    }
    if (!mHrOpen && mGlanceUpdCounter % GUI_CONFIG_MS_2_TICKS(60 * 1000) == 0) {
        presenter->requestSleepHrv(false);
    }
    mGlanceUpdCounter++;
}
