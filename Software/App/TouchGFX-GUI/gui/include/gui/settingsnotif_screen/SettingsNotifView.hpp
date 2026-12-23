#ifndef SETTINGSNOTIFVIEW_HPP
#define SETTINGSNOTIFVIEW_HPP

#include <gui_generated/settingsnotif_screen/SettingsNotifViewBase.hpp>
#include <gui/settingsnotif_screen/SettingsNotifPresenter.hpp>

/**
 * Settings > Notifications.
 *  - Messages / Calls / Email & other: R1 opens its vibration and sound.
 *  - Time on screen: R1 cycles Auto, 5 s, 10 s, 20 s.
 *  - Volume: R1 cycles Low, Medium, High and beeps at the new level.
 *  - Private: R1 toggles private notifications.
 * The labels are written in code (ASCII, Poppins): no TouchGFX texts yet.
 */
class SettingsNotifView : public SettingsNotifViewBase
{
public:
    SettingsNotifView();
    virtual ~SettingsNotifView() {}
    virtual void setupScreen();
    virtual void tearDownScreen();

    /// Re-reads the settings into every item.
    void refresh();

protected:
    virtual void handleKeyEvent(uint8_t key) override;
    void setItem(uint16_t id, const char *label, const char *tip, bool on = true);

    static const uint16_t LABEL_SIZE = 32;
    touchgfx::Unicode::UnicodeChar mLabel[LABEL_SIZE] {};
    touchgfx::Unicode::UnicodeChar mTip[LABEL_SIZE] {};
    touchgfx::Unicode::UnicodeChar mPrivacyLabel[LABEL_SIZE] {};
};

#endif // SETTINGSNOTIFVIEW_HPP
