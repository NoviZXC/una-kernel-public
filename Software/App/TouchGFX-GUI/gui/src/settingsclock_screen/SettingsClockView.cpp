#include <gui/settingsclock_screen/SettingsClockView.hpp>
#include "Time/TimeZoneTable.hpp"

SettingsClockView::SettingsClockView()
{

}

void SettingsClockView::setupScreen()
{
    SettingsClockViewBase::setupScreen();

    menu.setTitle(T_TEXT_CLOCK_UP);

    menu.setNumberOfItems(Gui::Config::Menu::Top::Settings::Clock::ID_COUNT);

    // SECONDS is temporarily hidden - see GuiConfig.hpp.

    // Each entry carries its current value as a tip, so both of its items are
    // configured by setFormat() / setDateOrder() / setTimeZone().
    setFormat(mFormat);
    setDateOrder(mDateOrder);
    setTimeZone(mTimeZone);
}

void SettingsClockView::tearDownScreen()
{
    SettingsClockViewBase::tearDownScreen();
}

void SettingsClockView::setPositionId(uint16_t id)
{
    menu.selectItem(id);
}

uint16_t SettingsClockView::getPositionId()
{
    return menu.getSelectedItem();
}

void SettingsClockView::setFormat(WatchSettingsLocal::Clock::Format format)
{
    mFormat = format;

    const TypedTextId tipId = (mFormat == WatchSettingsLocal::Clock::FMT_12H)
            ? T_TEXT_12_HR : T_TEXT_24_HR;

    MenuItemSelected *pS = nullptr;
    MenuItemNotSelected *pN = nullptr;
    pS = menu.getSelectedItem(Gui::Config::Menu::Top::Settings::Clock::ID_TIME_FORMAT);
    pN = menu.getNotSelectedItem(Gui::Config::Menu::Top::Settings::Clock::ID_TIME_FORMAT);

    pS->configTip(T_TEXT_TIME_FORMAT, tipId);
    pN->configTip(T_TEXT_TIME_FORMAT, tipId);

    menu.invalidate();
}

void SettingsClockView::setDateOrder(WatchSettingsLocal::Clock::DateOrder order)
{
    mDateOrder = order;

    const TypedTextId tipId = (mDateOrder == WatchSettingsLocal::Clock::DATE_MDY)
            ? T_TEXT_MM_DD : T_TEXT_DD_MM;

    MenuItemSelected *pS = nullptr;
    MenuItemNotSelected *pN = nullptr;
    pS = menu.getSelectedItem(Gui::Config::Menu::Top::Settings::Clock::ID_DATE_FORMAT);
    pN = menu.getNotSelectedItem(Gui::Config::Menu::Top::Settings::Clock::ID_DATE_FORMAT);

    pS->configTip(T_TEXT_DATE_FORMAT, tipId);
    pN->configTip(T_TEXT_DATE_FORMAT, tipId);

    menu.invalidate();
}

void SettingsClockView::setTimeZone(int16_t zone)
{
    mTimeZone = zone;

    // Auto, or the picked zone's city.
    constexpr uint16_t kTipLength = sizeof(mTimeZoneTip) / sizeof(mTimeZoneTip[0]) - 1;
    const TimeZoneTable::Zone *picked = TimeZoneTable::get(mTimeZone);
    if (picked != nullptr) {
        Unicode::strncpy(mTimeZoneTip, picked->label, kTipLength);
    } else {
        Unicode::strncpy(mTimeZoneTip, TypedText(T_TEXT_AUTO).getText(), kTipLength);
    }
    mTimeZoneTip[kTipLength] = 0;

    MenuItemSelected *pS = menu.getSelectedItem(Gui::Config::Menu::Top::Settings::Clock::ID_TIMEZONE);
    MenuItemNotSelected *pN = menu.getNotSelectedItem(Gui::Config::Menu::Top::Settings::Clock::ID_TIMEZONE);

    pS->configTip(T_TEXT_TIME_ZONE, mTimeZoneTip);
    pN->configTip(T_TEXT_TIME_ZONE, mTimeZoneTip);

    menu.invalidate();
}

void SettingsClockView::handleKeyEvent(uint8_t key)
{
    if (key == Gui::Config::Button::L1) {
        menu.selectPrev();
    }

    if (key == Gui::Config::Button::L2) {
        menu.selectNext();
    }

    if (key == Gui::Config::Button::R1) {
        uint32_t id = menu.getSelectedItem();

        switch (id) {
            // ID_SECONDS is temporarily hidden - see GuiConfig.hpp.
            case Gui::Config::Menu::Top::Settings::Clock::ID_TIME_FORMAT:
                presenter->setClockPicker(Model::ClockPicker::TIME_FORMAT);
                application().gotoSettingsClockFormatScreenNoTransition();
                break;
            case Gui::Config::Menu::Top::Settings::Clock::ID_DATE_FORMAT:
                presenter->setClockPicker(Model::ClockPicker::DATE_ORDER);
                application().gotoSettingsClockFormatScreenNoTransition();
                break;
            case Gui::Config::Menu::Top::Settings::Clock::ID_TIMEZONE:
                presenter->setClockPicker(Model::ClockPicker::TIME_ZONE);
                application().gotoSettingsClockFormatScreenNoTransition();
                break;
            default:
                break;
        };
    }

    if (key == Gui::Config::Button::R2) {
        application().gotoSettingsScreenNoTransition();
    }
}
