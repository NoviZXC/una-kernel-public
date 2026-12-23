#include <gui/settingsphone2_screen/SettingsPhone2View.hpp>
#include <gui/settingsphone2_screen/SettingsPhone2Presenter.hpp>

SettingsPhone2Presenter::SettingsPhone2Presenter(SettingsPhone2View& v)
    : view(v)
{

}

void SettingsPhone2Presenter::activate()
{
    // Reset idle timer
    model->resetIdleTimer();

    view.setPrivacy(model->getLocalSettings().notificationPrivacy);
    view.bonded(model->bleGetBondedCount());
    view.connected(model->bleIsConnected());
}

void SettingsPhone2Presenter::deactivate()
{

}

void SettingsPhone2Presenter::unpair()
{
    model->bleUnpair();
}

void SettingsPhone2Presenter::onBleBond(bool paired)
{
    view.bonded(model->bleGetBondedCount());
}

void SettingsPhone2Presenter::onBleConnect(bool connected)
{
    view.connected(connected);
}

void SettingsPhone2Presenter::startPairing()
{
    if (!model->bleIsPairingActive()) {
        model->bleStartPairing();
    }
}
void SettingsPhone2Presenter::savePrivacy(bool on)
{
    WatchSettingsLocal sett = model->getLocalSettings();
    sett.notificationPrivacy = on;
    model->saveLocalSettings(sett);
}
