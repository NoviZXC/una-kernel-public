#ifndef GLANCESVIEW_HPP
#define GLANCESVIEW_HPP

#include <gui_generated/glances_screen/GlancesViewBase.hpp>
#include <gui/glances_screen/GlancesPresenter.hpp>
#include <gui/common/HrChart.hpp>
#include <gui/common/GlanceChart.hpp>
#include <gui/containers/SleepReport.hpp>
#include <gui/containers/MenuGlances.hpp>
#include <gui/containers/Buttons.hpp>
#include <touchgfx/widgets/Box.hpp>
#include <touchgfx/widgets/TextAreaWithWildcard.hpp>

class GlancesView : public GlancesViewBase
{
public:
    GlancesView();
    virtual ~GlancesView() {}
    virtual void setupScreen();
    virtual void tearDownScreen();

    /// The selected item by identity (App::GlanceListOrder), not by place.
    void selectGlance(uint32_t id);
    /// For the next visit: the selected item, or the one selectGlance() asked
    /// for if no list has had it yet (MenuGlances::getGlanceToRemember()).
    uint32_t getSelectedGlance();

    void setNotifications(uint32_t count, const std::shared_ptr<PhoneNotification> &latest);
    void updAppList(const App::GlanceListRef &list);
    void setUtilityApps(const std::shared_ptr<std::vector<App::Item>> &apps);

    /// The list kept from the last visit, drawn as the screen opens.
    void showKeptList(const App::GlanceListRef &list);

    /// Heart-rate detail (R1 on a heart-rate glance): the answer to
    /// GlancesPresenter::requestHrHistory. Ignored when the detail is closed.
    void showHrHistory(const B2GEvent::HrHistory &evt);
    /// Step, activity, battery and sleep-HRV details (R1 on those glances).
    void showTrendBars(const B2GEvent::TrendBars &evt);
    void showBattHistory(const B2GEvent::BattHistory &evt);
    void showSleepHrv(const B2GEvent::SleepHrv &evt);
    /// The morning rest report (R1 on the Sleep HRV glance, or on the
    /// morning's sleep notification).
    void showSleepReport(const B2GEvent::SleepReport &evt);
protected:
    void openReport();
    void closeReport();
    SleepReport report;
    bool mReportOpen = false;
    bool mReportAsked = false;
    using Kind = MenuGlances::Kind;
    void openHrDetail();
    void openDetail(Kind kind);
    void closeHrDetail();
    void setHrScale(uint16_t minutes);
    void setView(uint8_t view);
    void requestDetail();
    void setHrVisible(bool on);
    void setChips(const char *left, const char *right, bool leftOn);
    template <class Chart> void placeHourLabels(const Chart &chart, int16_t chartX);
    void formatHour(touchgfx::Unicode::UnicodeChar *buf, uint8_t hour);

    Kind     mDetail = Kind::NONE;
    uint8_t  mView = 0;
    GlanceChart gChart;
    touchgfx::TextAreaWithOneWildcard scaleTop;
    touchgfx::TextAreaWithOneWildcard scaleBot;
    touchgfx::TextAreaWithOneWildcard note;
    touchgfx::Unicode::UnicodeChar scaleTopBuf[4]{};
    touchgfx::Unicode::UnicodeChar scaleBotBuf[4]{};
    touchgfx::Unicode::UnicodeChar noteBuf[16]{};

    static constexpr uint16_t kTextSize = 20;
    static constexpr uint8_t  kHourLabels = 5;
    static constexpr int16_t  kChartX = 18;
    static constexpr uint32_t kHrRefreshTicks = GUI_CONFIG_MS_2_TICKS(60 * 1000);

    bool     mHrOpen = false;
    uint16_t mHrMinutes = 60;
    uint32_t mHrRefresh = 0;

    HrChart hrChart;
    touchgfx::TextAreaWithOneWildcard hrValue;
    touchgfx::TextAreaWithOneWildcard hrAvg;
    touchgfx::TextAreaWithOneWildcard hrSub;
    touchgfx::TextAreaWithOneWildcard hrHour[kHourLabels];
    touchgfx::TextAreaWithOneWildcard hrScale4;
    touchgfx::TextAreaWithOneWildcard hrScale12;
    touchgfx::Box hrScaleBox;
    Buttons hrButtons;
    touchgfx::Unicode::UnicodeChar hrValueBuf[kTextSize]{};
    touchgfx::Unicode::UnicodeChar hrAvgBuf[8]{};
    touchgfx::Unicode::UnicodeChar hrSubBuf[24]{};
    touchgfx::Unicode::UnicodeChar hrHourBuf[kHourLabels][6]{};
    touchgfx::Unicode::UnicodeChar hrScale4Buf[6]{};
    touchgfx::Unicode::UnicodeChar hrScale12Buf[6]{};
    touchgfx::Unicode::UnicodeChar hrTitleBuf[16]{};

    virtual void handleKeyEvent(uint8_t key) override;

    uint16_t mCounter = Gui::Config::kGlanceScreenTimeout;
    uint16_t mGlanceUpdCounter = GUI_CONFIG_MS_2_TICKS(950); // first update will be in 50ms
    virtual void handleTickEvent() override;
};

#endif // GLANCESVIEW_HPP
