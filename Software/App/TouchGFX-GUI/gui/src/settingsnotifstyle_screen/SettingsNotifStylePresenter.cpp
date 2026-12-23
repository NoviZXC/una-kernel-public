#include <gui/settingsnotifstyle_screen/SettingsNotifStyleView.hpp>
#include <gui/settingsnotifstyle_screen/SettingsNotifStylePresenter.hpp>
#if !defined(SIMULATOR)
#include "NotificationApps.hpp"
#else // defined(SIMULATOR)
#include "../../../../Libs/Header/Components/Shared/NotificationApps.hpp"
#endif // defined(SIMULATOR)

SettingsNotifStylePresenter::SettingsNotifStylePresenter(SettingsNotifStyleView& v)
    : view(v)
{

}

void SettingsNotifStylePresenter::activate()
{
    model->resetIdleTimer();
    view.showPage();
}

void SettingsNotifStylePresenter::deactivate()
{
    stopPreview();
}

void SettingsNotifStylePresenter::saveStyle(bool sound, uint8_t style)
{
    WatchSettingsLocal s = model->getLocalSettings();
    const uint8_t k = kind();
    if (k >= WatchSettingsLocal::NotifAlerts::KINDS) {
        return;
    }
    if (sound) {
        s.notif.snd[k] = style;
    } else {
        s.notif.vib[k] = style;
    }
    NotifApps::SyncSwitches(s);
    model->saveLocalSettings(s);
}

void SettingsNotifStylePresenter::preview(bool sound, uint8_t style)
{
    model->resetIdleTimer();
    model->notificationStylePreview(sound, style, model->getLocalSettings().notif.level);
}

void SettingsNotifStylePresenter::stopPreview()
{
    model->notificationStylePreview(true, 0, 0);
    model->notificationStylePreview(false, 0, 0);
}
