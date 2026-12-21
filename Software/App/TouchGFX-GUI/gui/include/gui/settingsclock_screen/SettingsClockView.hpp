#ifndef SETTINGSCLOCKVIEW_HPP
#define SETTINGSCLOCKVIEW_HPP

#include <gui_generated/settingsclock_screen/SettingsClockViewBase.hpp>
#include <gui/settingsclock_screen/SettingsClockPresenter.hpp>

class SettingsClockView : public SettingsClockViewBase
{
public:
    SettingsClockView();
    virtual ~SettingsClockView() {}
    virtual void setupScreen();
    virtual void tearDownScreen();

    void setPositionId(uint16_t id);
    uint16_t getPositionId();

    void setFormat(WatchSettingsLocal::Clock::Format format);
    void setDateOrder(WatchSettingsLocal::Clock::DateOrder order);
    /** @brief Show the time zone, an index in TimeZoneTable or Auto, as the row's tip. */
    void setTimeZone(int16_t zone);

protected:
    WatchSettingsLocal::Clock::Format mFormat {};
    WatchSettingsLocal::Clock::DateOrder mDateOrder {};
    int16_t mTimeZone = WatchSettingsLocal::Clock::kTimeZoneAuto;
    /// The time zone row's tip: Auto, or a city of up to 13 characters.
    touchgfx::Unicode::UnicodeChar mTimeZoneTip[16]{};

    virtual void handleKeyEvent(uint8_t key) override;
};

#endif // SETTINGSCLOCKVIEW_HPP
