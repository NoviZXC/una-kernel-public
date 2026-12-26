#include <gui/phonenotification_screen/PhoneNotificationView.hpp>
#include <gui/phonenotification_screen/PhoneNotificationPresenter.hpp>

namespace {
bool isCallCategory(PhoneNotification::Category c)
{
    return c == PhoneNotification::Category::INCOMING_CALL ||
            c == PhoneNotification::Category::ACTIVE_CALL;
}
} // namespace

PhoneNotificationPresenter::PhoneNotificationPresenter(PhoneNotificationView& v)
    : view(v)
{

}

void PhoneNotificationPresenter::activate()
{
    // The accelerometer, for as long as the popup is up: a glance reveals a
    // private notification, and the popup stays while it is being read.
    model->notificationGlance(true);
    view.setPrivacy(model->getLocalSettings().notificationPrivacy);
    view.setScreenTime(model->getLocalSettings().notif.screenTimeS);
    view.setMoreText(model->getLocalSettings().notif.moreText);
    view.set12Hour(model->getLocalSettings().clock.format == WatchSettingsLocal::Clock::FMT_12H);
    view.setNotification(model->phoneNotificationGetNextActive());
    model->phoneNotificationSetUidForDetails(0);
    model->setPosNotificationListUid(0);
}

void PhoneNotificationPresenter::deactivate()
{
    model->notificationGlance(false);
    stopPlay();
}

void PhoneNotificationPresenter::onPhoneNotificationNew(std::shared_ptr<PhoneNotification> notification)
{
    view.setNotification(notification);
}

void PhoneNotificationPresenter::onPhoneNotificationListChanged(const std::vector<std::shared_ptr<PhoneNotification>> &list)
{
    uint32_t currentUid = view.getUid();

    if (view.isListMode()) {
        view.refresh();
        return;
    }

    std::shared_ptr<PhoneNotification> notification = model->phoneNotificationGetByUID(currentUid);
    if (notification) {
        view.setNotification(notification);
    }
}

void  PhoneNotificationPresenter::onPhoneNotificationRemoved(uint32_t uid, bool all)
{
    view.removed(uid, all);
}

void PhoneNotificationPresenter::play(PhoneNotification::Category category)
{
    model->phoneNotificationPlay(category);
}

void PhoneNotificationPresenter::stopPlay()
{
    model->phoneNotificationStop();
}

void PhoneNotificationPresenter::markAllShown()
{
    for (const auto &n : model->phoneNotificationGetAll()) {
        if (n && !isCallCategory(n->getCategory())) {
            n->markAsShown();
        }
    }
}

void PhoneNotificationPresenter::close()
{
    model->switchToNextPriorityScreen();
}

void PhoneNotificationPresenter::openSleepReport()
{
    model->setOpenSleepReport(true);
}

void PhoneNotificationPresenter::setDetailsUid(uint32_t uid)
{
    model->phoneNotificationSetUidForDetails(uid);
}

void PhoneNotificationPresenter::posAction(const std::shared_ptr<PhoneNotification> &notification)
{
    model->phoneNotificationPositiveAction(notification);
}

void PhoneNotificationPresenter::negAction(const std::shared_ptr<PhoneNotification> &notification)
{
    model->phoneNotificationNegativeAction(notification);
}

uint32_t PhoneNotificationPresenter::getTimePassMs(uint32_t notificationRxTimeMs)
{
    uint32_t timeNow = model->getTimeMs();
    if (timeNow > notificationRxTimeMs) {
        return (timeNow - notificationRxTimeMs);
    }

    return 0;
}


size_t PhoneNotificationPresenter::getBurst(std::shared_ptr<PhoneNotification> *out)
{
    // The model keeps at most a few dozen notifications; candidates beyond
    // the last 32 are too old to be part of a burst anyway.
    constexpr size_t kMaxCandidates = 32;
    std::shared_ptr<PhoneNotification> cand[kMaxCandidates];
    uint32_t rx[kMaxCandidates];
    size_t n = 0;

    const auto &all = model->phoneNotificationGetAll();
    for (auto it = all.rbegin(); it != all.rend() && n < kMaxCandidates; ++it) {
        const auto &p = *it;
        if (!p || p->isRead()) {
            continue;
        }
        const auto c = p->getCategory();
        if (c == PhoneNotification::Category::INCOMING_CALL ||
                c == PhoneNotification::Category::ACTIVE_CALL) {
            continue;
        }
        cand[n] = p;
        rx[n] = p->getRxTimeMs();
        n++;
    }

    uint8_t idx[NotifApps::kBurstMax];
    const size_t count = NotifApps::SelectBurst(rx, n, NotifApps::kBurstGapMs,
            NotifApps::kBurstMax, idx);
    for (size_t i = 0; i < count; ++i) {
        out[i] = cand[idx[i]];
    }
    return count;
}

void PhoneNotificationPresenter::onWristRaise()
{
    view.reveal();
}

uint32_t PhoneNotificationPresenter::callElapsedMs(const PhoneNotification &call)
{
    return getTimePassMs(model->phoneCallStartMs(call));
}

void PhoneNotificationPresenter::dismissCall(const std::shared_ptr<PhoneNotification> &call)
{
    model->phoneCallDismiss(call);
}

void PhoneNotificationPresenter::onNotificationFacing(bool facing)
{
    view.setFacing(facing);
}
