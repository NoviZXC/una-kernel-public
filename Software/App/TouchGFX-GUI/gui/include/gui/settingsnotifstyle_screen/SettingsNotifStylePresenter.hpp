#ifndef SETTINGSNOTIFSTYLEPRESENTER_HPP
#define SETTINGSNOTIFSTYLEPRESENTER_HPP

#include <gui/model/ModelListener.hpp>
#include <mvp/Presenter.hpp>

using namespace touchgfx;

class SettingsNotifStyleView;

/**
 * Settings > Notifications > (a kind): its vibration and sound, each chosen
 * from a list that plays every style as the selection reaches it.
 */
class SettingsNotifStylePresenter : public touchgfx::Presenter, public ModelListener
{
public:
    SettingsNotifStylePresenter(SettingsNotifStyleView& v);

    virtual void activate();
    virtual void deactivate();
    virtual ~SettingsNotifStylePresenter() {}

    uint8_t kind() { return model->getNotifEditKind(); }
    const WatchSettingsLocal &settings() { return model->getLocalSettings(); }
    void saveStyle(bool sound, uint8_t style);
    void preview(bool sound, uint8_t style);
    void stopPreview();

private:
    SettingsNotifStylePresenter();

    SettingsNotifStyleView& view;
};

#endif // SETTINGSNOTIFSTYLEPRESENTER_HPP
