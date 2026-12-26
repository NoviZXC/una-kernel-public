#include <gui/glances_screen/GlancesView.hpp>
#include <gui/glances_screen/GlancesPresenter.hpp>

GlancesPresenter::GlancesPresenter(GlancesView& v)
    : view(v)
{

}

void GlancesPresenter::activate()
{
    // What the screen showed last time, on this very frame: the kernel's
    // first list follows once the glance apps have been asked to start, which
    // takes long enough to see. Before the position, which needs the items.
    const App::GlanceListRef last = model->getLastGlanceList();
    if (last) {
        view.showKeptList(last);
    }

    // The utility apps R1 can open, known since boot, then asked for again in
    // case one has been installed or removed.
    const Model::AppCache* cache = model->appCache(App::Type::kUtility);
    if (cache != nullptr && cache->list != nullptr) {
        view.setUtilityApps(cache->list);
    }
    model->appRequestList(App::Type::kUtility);

    // The item the user was on, by app: selected now if the kept list has
    // it, otherwise as soon as a list does.
    view.selectGlance(model->getGlancesSelected());

    // Reset nested menu position
    model->setPosNotificationListUid(0);

    // Reset idle timer
    model->resetIdleTimer();

    onPhoneNotificationListChanged(model->phoneNotificationGetAll());

    // Start Glances
    mGlancesStopped = false;
    model->appGlancesStart();

    requestGlanceList();
    requestSleepHrv(false);
}

void GlancesPresenter::deactivate()
{
    model->setGlancesSelected(view.getSelectedGlance());
    stopGlances();
}

void GlancesPresenter::stopGlances()
{
    // Once a visit: a glance app that keeps running would be told twice.
    if (mGlancesStopped) {
        return;
    }
    mGlancesStopped = true;
    model->appGlancesStop();
}

void GlancesPresenter::onPhoneNotificationListChanged(const std::vector<std::shared_ptr<PhoneNotification>> &list)
{
    // The list is in the order they arrived: the newest is the last one.
    view.setNotifications(static_cast<uint32_t>(list.size()),
            list.empty() ? std::shared_ptr<PhoneNotification>() : list.back());
}

void GlancesPresenter::onAppGlanceList(const App::GlanceListRef &list)
{
    view.updAppList(list);
}

void GlancesPresenter::onAppList(App::Type type, const std::shared_ptr<std::vector<App::Item>> &list)
{
    if (type != App::Type::kUtility) {
        return;
    }

    view.setUtilityApps(list);
}

bool GlancesPresenter::appStart(uint32_t pid)
{
    // The glances first. Each one running holds an image slot, and with enough
    // of them installed there is none left for the app. They let go on their
    // own threads, so this is a head start, not a guarantee: a launch that
    // still finds no room is retried by the Backend, or reported to the user,
    // as from any menu.
    stopGlances();

    return model->appStart(pid, Gui::Config::AppLaunchOrigin::GLANCES);
}

void GlancesPresenter::requestGlanceList()
{
    // Request app list for glances
    model->appGlancesUpdate();
}

void GlancesPresenter::requestHrHistory(uint16_t minutes)
{
    model->hrHistoryRequest(minutes);
}

void GlancesPresenter::onHrHistory(const B2GEvent::HrHistory &evt)
{
    view.showHrHistory(evt);
}

void GlancesPresenter::requestTrend(uint8_t kind, uint8_t view)
{
    model->trendRequest(kind, view);
}

void GlancesPresenter::requestSleepHrv(bool withHistory)
{
    model->sleepHrvRequest(withHistory);
}

void GlancesPresenter::requestSleepReport()
{
    model->sleepReportRequest();
}

bool GlancesPresenter::takeOpenSleepReport()
{
    return model->takeOpenSleepReport();
}

void GlancesPresenter::onSleepReport(const B2GEvent::SleepReport &evt)
{
    view.showSleepReport(evt);
}

void GlancesPresenter::onTrendBars(const B2GEvent::TrendBars &evt)
{
    view.showTrendBars(evt);
}

void GlancesPresenter::onBattHistory(const B2GEvent::BattHistory &evt)
{
    view.showBattHistory(evt);
}

void GlancesPresenter::onSleepHrv(const B2GEvent::SleepHrv &evt)
{
    view.showSleepHrv(evt);
}

bool GlancesPresenter::is12Hour()
{
    return model->getLocalSettings().clock.format == WatchSettingsLocal::Clock::FMT_12H;
}
