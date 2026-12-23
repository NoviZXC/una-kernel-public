#ifndef SETTINGSPHONE2VIEW_HPP
#define SETTINGSPHONE2VIEW_HPP

#include <gui_generated/settingsphone2_screen/SettingsPhone2ViewBase.hpp>
#include <gui/settingsphone2_screen/SettingsPhone2Presenter.hpp>

class SettingsPhone2View : public SettingsPhone2ViewBase
{
public:
    SettingsPhone2View();
    virtual ~SettingsPhone2View() {}
    virtual void setupScreen();
    virtual void tearDownScreen();

    void connected(bool connected);
    void bonded(uint8_t count);
    /// Show whether private notifications are on, on their toggle.
    void setPrivacy(bool on);

protected:
    virtual void handleKeyEvent(uint8_t key) override;

private:
    bool mPrivacy = true;
    // No TouchGFX text exists for this label yet; the menu copies it.
    touchgfx::Unicode::UnicodeChar mPrivacyLabel[24] {};
};

#endif // SETTINGSPHONE2VIEW_HPP
