#ifndef SETTINGSNOTIFSTYLEVIEW_HPP
#define SETTINGSNOTIFSTYLEVIEW_HPP

#include <gui_generated/settingsnotifstyle_screen/SettingsNotifStyleViewBase.hpp>
#include <gui/settingsnotifstyle_screen/SettingsNotifStylePresenter.hpp>

/**
 * One kind of notification (messages, calls, email & other), in two steps
 * on the same screen:
 *  - Page: "Vibration" and "Sound" with the current style. R1 opens the
 *    list, R2 goes back to Settings > Notifications.
 *  - List: the styles, softest first. L1/L2 move and the watch plays the
 *    style it lands on; R1 keeps it, R2 goes back without changing it.
 */
class SettingsNotifStyleView : public SettingsNotifStyleViewBase
{
public:
    SettingsNotifStyleView();
    virtual ~SettingsNotifStyleView() {}
    virtual void setupScreen();
    virtual void tearDownScreen();

    void showPage();

protected:
    enum class Mode { Page, VibList, SndList };

    virtual void handleKeyEvent(uint8_t key) override;
    void showList(bool sound);
    void previewSelected();

    Mode mMode = Mode::Page;
    uint8_t mCurrent = 0;      ///< The saved style, in list mode.

    static const uint16_t LABEL_SIZE = 32;
    touchgfx::Unicode::UnicodeChar mLabel[LABEL_SIZE] {};
    touchgfx::Unicode::UnicodeChar mTip[LABEL_SIZE] {};
};

#endif // SETTINGSNOTIFSTYLEVIEW_HPP
