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
    const std::shared_ptr<std::vector<App::GlanceData>> last = model->getLastGlanceList();
    if (last) {
        view.showKeptList(last);
    }

    // The item the user was on, by app: selected now if the kept list has
    // it, otherwise as soon as a list does.
    view.selectGlance(model->getGlancesSelected());

    // Reset nested menu position
    model->setPosNotificationListUid(0);

    // Reset idle timer
    model->resetIdleTimer();

    onPhoneNotificationListChanged(model->phoneNotificationGetAll());

    // Start Glances
    model->appGlancesStart();

    requestGlanceList();
}

void GlancesPresenter::deactivate()
{
    model->setGlancesSelected(view.getSelectedGlance());
    // Stop Glances
    model->appGlancesStop();
}

void GlancesPresenter::onPhoneNotificationListChanged(const std::vector<std::shared_ptr<PhoneNotification>> &list)
{
    uint32_t calls = 0;
    uint32_t emails = 0;
    uint32_t massages = 0;

    for (auto &notification : list) {
        if (notification->getCategory() == PhoneNotification::Category::ACTIVE_CALL ||
            notification->getCategory() == PhoneNotification::Category::INCOMING_CALL ||
            notification->getCategory() == PhoneNotification::Category::MISSED_CALL) {
            calls++;
        } else if (notification->getCategory() == PhoneNotification::Category::EMAIL) {
            emails++;
        } else {
            massages++;
        }
    }
    view.setNotifications(calls, emails, massages);
}

void GlancesPresenter::onAppGlanceList(const std::shared_ptr<std::vector<App::GlanceData>> &list)
{
    view.updAppList(list);
}

void GlancesPresenter::requestGlanceList()
{
    // Request app list for glances
    model->appGlancesUpdate();
}
