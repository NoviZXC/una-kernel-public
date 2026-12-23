#include <gui/settingsnotif_screen/SettingsNotifView.hpp>
#include <gui/settingsnotif_screen/SettingsNotifPresenter.hpp>
#if !defined(SIMULATOR)
#include "NotificationApps.hpp"
#else // defined(SIMULATOR)
#include "../../../../Libs/Header/Components/Shared/NotificationApps.hpp"
#endif // defined(SIMULATOR)

SettingsNotifPresenter::SettingsNotifPresenter(SettingsNotifView& v)
    : view(v)
{

}

void SettingsNotifPresenter::activate()
{
    model->resetIdleTimer();
    view.refresh();
}

void SettingsNotifPresenter::deactivate()
{

}

void SettingsNotifPresenter::save(const WatchSettingsLocal &sett)
{
    WatchSettingsLocal s = sett;
    NotifApps::SyncSwitches(s);
    model->saveLocalSettings(s);
}

void SettingsNotifPresenter::editKind(uint8_t kind)
{
    model->setNotifEditKind(kind);
}

void SettingsNotifPresenter::previewVolume(uint8_t level)
{
    model->notificationStylePreview(true, NotifApps::SND_BEEP, level);
}
