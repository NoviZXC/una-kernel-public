#ifndef GLANCESPRESENTER_HPP
#define GLANCESPRESENTER_HPP

#include <gui/model/ModelListener.hpp>
#include <mvp/Presenter.hpp>

using namespace touchgfx;

class GlancesView;

class GlancesPresenter : public touchgfx::Presenter, public ModelListener
{
public:
    GlancesPresenter(GlancesView& v);

    /**
     * The activate function is called automatically when this screen is "switched in"
     * (ie. made active). Initialization logic can be placed here.
     */
    virtual void activate();

    /**
     * The deactivate function is called automatically when this screen is "switched out"
     * (ie. made inactive). Teardown functionality can be placed here.
     */
    virtual void deactivate();

    virtual ~GlancesPresenter() {}

    virtual void onPhoneNotificationListChanged(const std::vector<std::shared_ptr<PhoneNotification>> &list) override;
    virtual void onAppGlanceList(const App::GlanceListRef &list) override;
    virtual void onAppList(App::Type type, const std::shared_ptr<std::vector<App::Item>> &list) override;

    void requestGlanceList();
    void requestHrHistory(uint16_t minutes);
    bool is12Hour();
    virtual void onHrHistory(const B2GEvent::HrHistory &evt) override;
    void requestTrend(uint8_t kind, uint8_t view);
    void requestSleepHrv(bool withHistory);
    virtual void onTrendBars(const B2GEvent::TrendBars &evt) override;
    virtual void onBattHistory(const B2GEvent::BattHistory &evt) override;
    virtual void onSleepHrv(const B2GEvent::SleepHrv &evt) override;
    void requestSleepReport();
    bool takeOpenSleepReport();
    virtual void onSleepReport(const B2GEvent::SleepReport &evt) override;

    /// Open the app @p pid; leaving it comes back to the glances.
    bool appStart(uint32_t pid);

private:
    GlancesPresenter();

    /// Tell the glance apps their screen is gone, once.
    void stopGlances();

    bool mGlancesStopped = false;

    GlancesView& view;
};

#endif // GLANCESPRESENTER_HPP
