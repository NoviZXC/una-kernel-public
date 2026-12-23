#ifndef SETTINGSNOTIFPRESENTER_HPP
#define SETTINGSNOTIFPRESENTER_HPP

#include <gui/model/ModelListener.hpp>
#include <mvp/Presenter.hpp>

using namespace touchgfx;

class SettingsNotifView;

/**
 * Settings > Notifications: how each kind of phone notification alerts,
 * how long a message stays on screen, the beep volume and private mode.
 */
class SettingsNotifPresenter : public touchgfx::Presenter, public ModelListener
{
public:
    SettingsNotifPresenter(SettingsNotifView& v);

    virtual void activate();
    virtual void deactivate();
    virtual ~SettingsNotifPresenter() {}

    const WatchSettingsLocal &settings() { return model->getLocalSettings(); }
    void save(const WatchSettingsLocal &sett);
    /// Opens the styles of one kind (WatchSettingsLocal::NotifAlerts::Kind).
    void editKind(uint8_t kind);
    void previewVolume(uint8_t level);

private:
    SettingsNotifPresenter();

    SettingsNotifView& view;
};

#endif // SETTINGSNOTIFPRESENTER_HPP
