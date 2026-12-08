#include <gui/settingsvibration_screen/SettingsVibrationView.hpp>

SettingsVibrationView::SettingsVibrationView()
{

}

void SettingsVibrationView::setupScreen()
{
    SettingsVibrationViewBase::setupScreen();

    menu.setTitle(T_TEXT_VIBRATION_UC);

    menu.setNumberOfItems(Gui::Config::Menu::Top::Settings::Vibration::ID_COUNT);

    MenuItemSelected *pS = nullptr;

    // BUTTONS
    pS = menu.getSelectedItem(Gui::Config::Menu::Top::Settings::Vibration::ID_BUTTONS);
    pS->configToggle(T_TEXT_BUTTONS);
    pS->setMsgTypedTextId(T_TMP_SEMIBOLD_25);
    setButtons(mButtons);

    // MSG_AND_CALLS
    pS = menu.getSelectedItem(Gui::Config::Menu::Top::Settings::Vibration::ID_MSG_AND_CALLS);
    pS->configToggle(T_TEXT_MSG_DOT_AND_BR_CALLS);
    pS->setMsgTypedTextId(T_TMP_SEMIBOLD_25);
    setMsgCalls(mMsgCalls);

    // LEVEL (configured in full by setLevel())
    setLevel(mLevel);

    // ALERTS
    pS = menu.getSelectedItem(Gui::Config::Menu::Top::Settings::Vibration::ID_ALERTS);
    pS->configToggle(T_TEXT_ALERTS);
    pS->setMsgTypedTextId(T_TMP_SEMIBOLD_25);
    setAlerts(mAlerts);

    menu.invalidate();
}

void SettingsVibrationView::tearDownScreen()
{
    SettingsVibrationViewBase::tearDownScreen();
}

void SettingsVibrationView::setButtons(bool state)
{
    mButtons = state;

    MenuItemSelected *pS = nullptr;
    MenuItemNotSelected *pN = nullptr;
    pS = menu.getSelectedItem(Gui::Config::Menu::Top::Settings::Vibration::ID_BUTTONS);
    pN = menu.getNotSelectedItem(Gui::Config::Menu::Top::Settings::Vibration::ID_BUTTONS);

    pS->setToggle(mButtons);

    pN->configTip(T_TEXT_BUTTONS, state ? T_TEXT_ON_UC : T_TEXT_OFF_UC);
    pN->setTipColor(state ? Gui::Config::Color::MENU_NOT_SELECTED_TIP_ON : Gui::Config::Color::MENU_NOT_SELECTED_TIP_OFF);

    menu.invalidate();
}

void SettingsVibrationView::setMsgCalls(bool state)
{
    mMsgCalls = state;

    MenuItemSelected *pS = nullptr;
    MenuItemNotSelected *pN = nullptr;
    pS = menu.getSelectedItem(Gui::Config::Menu::Top::Settings::Vibration::ID_MSG_AND_CALLS);
    pN = menu.getNotSelectedItem(Gui::Config::Menu::Top::Settings::Vibration::ID_MSG_AND_CALLS);

    pS->setToggle(mMsgCalls);

    pN->configTip(T_TEXT_MSG_DOT_AND_CALLS, state ? T_TEXT_ON_UC : T_TEXT_OFF_UC);
    pN->setTipColor(state ? Gui::Config::Color::MENU_NOT_SELECTED_TIP_ON : Gui::Config::Color::MENU_NOT_SELECTED_TIP_OFF);

    menu.invalidate();
}

void SettingsVibrationView::setAlerts(bool state)
{
    mAlerts = state;

    MenuItemSelected *pS = nullptr;
    MenuItemNotSelected *pN = nullptr;
    pS = menu.getSelectedItem(Gui::Config::Menu::Top::Settings::Vibration::ID_ALERTS);
    pN = menu.getNotSelectedItem(Gui::Config::Menu::Top::Settings::Vibration::ID_ALERTS);

    pS->setToggle(mAlerts);

    pN->configTip(T_TEXT_ALERTS, state ? T_TEXT_ON_UC : T_TEXT_OFF_UC);
    pN->setTipColor(state ? Gui::Config::Color::MENU_NOT_SELECTED_TIP_ON : Gui::Config::Color::MENU_NOT_SELECTED_TIP_OFF);

    menu.invalidate();
}

void SettingsVibrationView::setLevel(uint8_t level)
{
    mLevel = NotificationVibration::sanitize(level);

    // "Strength" with the level under it, e.g. "3 of 5". Built at run time:
    // the generated texts have no such label.
    touchgfx::Unicode::UnicodeChar label[16];
    touchgfx::Unicode::strncpy(label, "Strength", 16);
    touchgfx::Unicode::UnicodeChar value[16];
    touchgfx::Unicode::snprintf(value, 16, "%u of %u",
            static_cast<unsigned>(mLevel), static_cast<unsigned>(NotificationVibration::kMaxLevel));

    menu.getSelectedItem(Gui::Config::Menu::Top::Settings::Vibration::ID_LEVEL)->configTip(label, value);

    MenuItemNotSelected *pN =
            menu.getNotSelectedItem(Gui::Config::Menu::Top::Settings::Vibration::ID_LEVEL);
    pN->configTip(label, value);
    pN->setTipColor(Gui::Config::Color::MENU_NOT_SELECTED_TIP_ON);

    menu.invalidate();
}

void SettingsVibrationView::handleKeyEvent(uint8_t key)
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
            case Gui::Config::Menu::Top::Settings::Vibration::ID_BUTTONS:
                mButtons = !mButtons;
                setButtons(mButtons);
                presenter->saveButtons(mButtons);
                break;
            case Gui::Config::Menu::Top::Settings::Vibration::ID_MSG_AND_CALLS:
                mMsgCalls = !mMsgCalls;
                setMsgCalls(mMsgCalls);
                presenter->saveMsgCalls(mMsgCalls);
                break;
            case Gui::Config::Menu::Top::Settings::Vibration::ID_LEVEL:
                // Step 1, 2, ... 5, 1, and vibrate so the user feels the level.
                setLevel(NotificationVibration::next(mLevel));
                presenter->saveLevel(mLevel);
                break;
            case Gui::Config::Menu::Top::Settings::Vibration::ID_ALERTS:
                mAlerts = !mAlerts;
                setAlerts(mAlerts);
                presenter->saveAlerts(mAlerts);
                break;
            default:
                break;
        };
    }

    if (key == Gui::Config::Button::R2) {
        application().gotoSettingsScreenNoTransition();
    }
}