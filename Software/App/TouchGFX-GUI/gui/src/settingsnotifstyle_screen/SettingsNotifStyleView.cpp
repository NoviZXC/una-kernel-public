#include <gui/settingsnotifstyle_screen/SettingsNotifStyleView.hpp>
#if !defined(SIMULATOR)
#include "NotificationApps.hpp"
#else // defined(SIMULATOR)
#include "../../../../Libs/Header/Components/Shared/NotificationApps.hpp"
#endif // defined(SIMULATOR)
#include <images/BitmapDatabase.hpp>

namespace {
enum PageId { PAGE_VIBRATION = 0, PAGE_SOUND, PAGE_COUNT };
} // namespace

SettingsNotifStyleView::SettingsNotifStyleView()
{

}

void SettingsNotifStyleView::setupScreen()
{
    SettingsNotifStyleViewBase::setupScreen();
}

void SettingsNotifStyleView::tearDownScreen()
{
    SettingsNotifStyleViewBase::tearDownScreen();
}

void SettingsNotifStyleView::showPage()
{
    const uint8_t k = presenter->kind();
    const auto &n = presenter->settings().notif;
    const uint8_t vib = k < WatchSettingsLocal::NotifAlerts::KINDS ? n.vib[k] : 0;
    const uint8_t snd = k < WatchSettingsLocal::NotifAlerts::KINDS ? n.snd[k] : 0;
    const bool backFromSound = mMode == Mode::SndList;

    mMode = Mode::Page;
    menu.setTitle(T_TEXT_NOTIF_DOT_UC);
    menu.setNumberOfItems(PAGE_COUNT);

    const char *labels[PAGE_COUNT] = {"Vibration", "Sound"};
    const char *tips[PAGE_COUNT] = {NotifApps::VibName(vib), NotifApps::SndName(snd)};
    for (uint8_t i = 0; i < PAGE_COUNT; ++i) {
        Unicode::strncpy(mLabel, labels[i], LABEL_SIZE - 1);
        Unicode::strncpy(mTip, tips[i], LABEL_SIZE - 1);
        MenuItemSelected *pS = menu.getSelectedItem(i);
        pS->configTip(mLabel, mTip);
        pS->setMsgTypedTextId(T_TMP_SEMIBOLD_25);
        MenuItemNotSelected *pN = menu.getNotSelectedItem(i);
        pN->configTip(mLabel, mTip);
        pN->setTipColor(Gui::Config::Color::MENU_NOT_SELECTED_TIP_ON);
    }
    menu.snapToItem(backFromSound ? PAGE_SOUND : PAGE_VIBRATION);
    menu.invalidate();
}

void SettingsNotifStyleView::showList(bool sound)
{
    const uint8_t k = presenter->kind();
    const auto &n = presenter->settings().notif;
    mCurrent = k < WatchSettingsLocal::NotifAlerts::KINDS ? (sound ? n.snd[k] : n.vib[k]) : 0;
    mMode = sound ? Mode::SndList : Mode::VibList;

    const uint8_t count = sound ? static_cast<uint8_t>(NotifApps::SND_COUNT)
                                : static_cast<uint8_t>(NotifApps::VIB_COUNT);
    menu.setTitle(sound ? T_TEXT_SOUNDS_UC : T_TEXT_VIBRATION_UC);
    menu.setNumberOfItems(count);

    for (uint8_t i = 0; i < count; ++i) {
        Unicode::strncpy(mLabel, sound ? NotifApps::SndName(i) : NotifApps::VibName(i), LABEL_SIZE - 1);
        MenuItemSelected *pS = menu.getSelectedItem(i);
        MenuItemNotSelected *pN = menu.getNotSelectedItem(i);
        if (i == mCurrent) {
            // The one in use carries a tick, as in the other choice menus.
            pS->configIcon(BITMAP_MENUASSETS_TICK_ID, mLabel);
            pN->configIcon(BITMAP_MENUASSETS_TICK_ID, mLabel);
        } else {
            pS->config(mLabel);
            pN->config(mLabel);
        }
        pS->setMsgTypedTextId(T_TMP_SEMIBOLD_25);
    }
    menu.snapToItem(mCurrent);
    menu.invalidate();
}

void SettingsNotifStyleView::previewSelected()
{
    presenter->preview(mMode == Mode::SndList, static_cast<uint8_t>(menu.getSelectedItem()));
}

void SettingsNotifStyleView::handleKeyEvent(uint8_t key)
{
    if (key == Gui::Config::Button::L1) {
        menu.selectPrev();
        if (mMode != Mode::Page) {
            previewSelected();
        }
    }
    if (key == Gui::Config::Button::L2) {
        menu.selectNext();
        if (mMode != Mode::Page) {
            previewSelected();
        }
    }
    if (key == Gui::Config::Button::R1) {
        if (mMode == Mode::Page) {
            showList(menu.getSelectedItem() == PAGE_SOUND);
            previewSelected();
        } else {
            presenter->saveStyle(mMode == Mode::SndList, static_cast<uint8_t>(menu.getSelectedItem()));
            presenter->stopPreview();
            showPage();
        }
    }
    if (key == Gui::Config::Button::R2) {
        if (mMode == Mode::Page) {
            application().gotoSettingsNotifScreenNoTransition();
        } else {
            presenter->stopPreview();
            showPage();
        }
    }
}
