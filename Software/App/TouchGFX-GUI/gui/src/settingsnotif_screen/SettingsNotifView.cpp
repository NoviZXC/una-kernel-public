#include <gui/settingsnotif_screen/SettingsNotifView.hpp>
#if !defined(SIMULATOR)
#include "NotificationApps.hpp"
#else // defined(SIMULATOR)
#include "../../../../Libs/Header/Components/Shared/NotificationApps.hpp"
#endif // defined(SIMULATOR)
#include <cstdio>

namespace {
using Alerts = WatchSettingsLocal::NotifAlerts;
namespace Ids = Gui::Config::Menu::Top::Settings::Notifications;

const char *kindLabel(uint8_t kind)
{
    switch (kind) {
        case Alerts::MESSAGES: return "Messages";
        case Alerts::CALLS:    return "Calls";
        default:               return "Email & other";
    }
}

const char *volumeName(uint8_t level)
{
    switch (level) {
        case 1:  return "Low";
        case 3:  return "High";
        default: return "Medium";
    }
}
} // namespace

SettingsNotifView::SettingsNotifView()
{

}

void SettingsNotifView::setupScreen()
{
    SettingsNotifViewBase::setupScreen();

    menu.setTitle(T_TEXT_NOTIF_DOT_UC);
    menu.setNumberOfItems(Ids::ID_COUNT);
    refresh();
}

void SettingsNotifView::tearDownScreen()
{
    SettingsNotifViewBase::tearDownScreen();
}

void SettingsNotifView::setItem(uint16_t id, const char *label, const char *tip, bool on)
{
    Unicode::strncpy(mLabel, label, LABEL_SIZE - 1);
    mLabel[LABEL_SIZE - 1] = 0;
    Unicode::strncpy(mTip, tip, LABEL_SIZE - 1);
    mTip[LABEL_SIZE - 1] = 0;

    MenuItemSelected *pS = menu.getSelectedItem(id);
    pS->configTip(mLabel, mTip);
    pS->setMsgTypedTextId(T_TMP_SEMIBOLD_25);

    MenuItemNotSelected *pN = menu.getNotSelectedItem(id);
    pN->configTip(mLabel, mTip);
    // Amber for a value that is on, teal for off, as in the other menus.
    pN->setTipColor(on ? Gui::Config::Color::MENU_NOT_SELECTED_TIP_ON
                       : Gui::Config::Color::MENU_NOT_SELECTED_TIP_OFF);
}

void SettingsNotifView::refresh()
{
    const WatchSettingsLocal &s = presenter->settings();
    const Alerts &n = s.notif;
    char tip[40];

    for (uint8_t k = 0; k < Alerts::KINDS; ++k) {
        // "Pulse + Beep", "Standard", "Silent"
        if (n.vib[k] == 0 && n.snd[k] == 0) {
            std::snprintf(tip, sizeof(tip), "Silent");
        } else if (n.snd[k] == 0) {
            std::snprintf(tip, sizeof(tip), "%s", NotifApps::VibName(n.vib[k]));
        } else if (n.vib[k] == 0) {
            std::snprintf(tip, sizeof(tip), "Sound: %s", NotifApps::SndName(n.snd[k]));
        } else {
            std::snprintf(tip, sizeof(tip), "%s + %s", NotifApps::VibName(n.vib[k]),
                    NotifApps::SndName(n.snd[k]));
        }
        setItem(Ids::ID_MESSAGES + k, kindLabel(k), tip, n.vib[k] != 0 || n.snd[k] != 0);
    }

    if (n.screenTimeS == 0) {
        std::snprintf(tip, sizeof(tip), "Auto");
    } else {
        std::snprintf(tip, sizeof(tip), "%u s", (unsigned)n.screenTimeS);
    }
    setItem(Ids::ID_SCREEN_TIME, "Time on screen", tip);

    // How long a notification lights the screen.
    if (n.lightS == 0) {
        std::snprintf(tip, sizeof(tip), "Off");
    } else {
        std::snprintf(tip, sizeof(tip), "%u s", (unsigned)n.lightS);
    }
    setItem(Ids::ID_LIGHT, "Backlight", tip, n.lightS != 0);

    // How a message is laid out: the classic screen or six lines of text.
    setItem(Ids::ID_LAYOUT, "Layout", n.moreText ? "More text" : "Classic");

    setItem(Ids::ID_VOLUME, "Beep volume", volumeName(n.level));

    // Private: a toggle, as in the other settings menus.
    Unicode::strncpy(mPrivacyLabel, "Private", LABEL_SIZE - 1);
    MenuItemSelected *pS = menu.getSelectedItem(Ids::ID_PRIVACY);
    pS->configToggle(mPrivacyLabel);
    pS->setMsgTypedTextId(T_TMP_SEMIBOLD_25);
    pS->setToggle(s.notificationPrivacy);
    MenuItemNotSelected *pN = menu.getNotSelectedItem(Ids::ID_PRIVACY);
    pN->configTip(mPrivacyLabel, s.notificationPrivacy ? T_TEXT_ON_UC : T_TEXT_OFF_UC);
    pN->setTipColor(s.notificationPrivacy ? Gui::Config::Color::MENU_NOT_SELECTED_TIP_ON
                                          : Gui::Config::Color::MENU_NOT_SELECTED_TIP_OFF);

    menu.invalidate();
}

void SettingsNotifView::handleKeyEvent(uint8_t key)
{
    if (key == Gui::Config::Button::L1) {
        menu.selectPrev();
    }
    if (key == Gui::Config::Button::L2) {
        menu.selectNext();
    }
    if (key == Gui::Config::Button::R1) {
        WatchSettingsLocal s = presenter->settings();
        const uint16_t id = menu.getSelectedItem();
        switch (id) {
            case Ids::ID_MESSAGES:
            case Ids::ID_CALLS:
            case Ids::ID_OTHER:
                presenter->editKind(static_cast<uint8_t>(id - Ids::ID_MESSAGES));
                application().gotoSettingsNotifStyleScreenNoTransition();
                return;
            case Ids::ID_SCREEN_TIME: {
                // Next value in Auto, 5, 10, 20.
                const auto &times = Alerts::kScreenTimesS;
                const size_t count = sizeof(times) / sizeof(times[0]);
                size_t i = 0;
                while (i < count && times[i] != s.notif.screenTimeS) {
                    i++;
                }
                s.notif.screenTimeS = times[(i + 1) % count];
                break;
            }
            case Ids::ID_LIGHT: {
                // Next value in Off, 1, 5, 10, 15, 20.
                const auto &times = Alerts::kLightTimesS;
                const size_t count = sizeof(times) / sizeof(times[0]);
                size_t i = 0;
                while (i < count && times[i] != s.notif.lightS) {
                    i++;
                }
                s.notif.lightS = times[(i + 1) % count];
                break;
            }
            case Ids::ID_LAYOUT:
                s.notif.moreText = !s.notif.moreText;
                break;
            case Ids::ID_VOLUME:
                s.notif.level = static_cast<uint8_t>(s.notif.level % 3 + 1);
                presenter->previewVolume(s.notif.level);
                break;
            case Ids::ID_PRIVACY:
                s.notificationPrivacy = !s.notificationPrivacy;
                break;
            default:
                return;
        }
        presenter->save(s);
        refresh();
    }
    if (key == Gui::Config::Button::R2) {
        application().gotoSettingsScreenNoTransition();
    }
}
