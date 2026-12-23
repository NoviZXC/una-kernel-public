#include <gui/glances_screen/GlancesView.hpp>

GlancesView::GlancesView()
{

}

void GlancesView::setupScreen()
{
    GlancesViewBase::setupScreen();

    title.set(T_TEXT_GLANCES_UC);
}

void GlancesView::tearDownScreen()
{
    GlancesViewBase::tearDownScreen();
}

void GlancesView::selectGlance(uint32_t id)
{
    menu.selectGlance(id);
}

uint32_t GlancesView::getSelectedGlance()
{
    return menu.getGlanceToRemember();
}

void GlancesView::updAppList(const App::GlanceListRef &list)
{
    menu.updAppList(list);
}

void GlancesView::setUtilityApps(const std::shared_ptr<std::vector<App::Item>> &apps)
{
    menu.setUtilityApps(apps);
}

void GlancesView::showKeptList(const App::GlanceListRef &list)
{
    menu.updAppList(list);
}

void GlancesView::setNotifications(uint32_t callsNum, uint32_t emailsNum, uint32_t msgsNum)
{
    menu.setNotifications(callsNum, emailsNum, msgsNum);
}

void GlancesView::handleKeyEvent(uint8_t key)
{
    if (key == Gui::Config::Button::L1) {
        mCounter = Gui::Config::kGlanceScreenTimeout;
        menu.selectPrev();
    }

    if (key == Gui::Config::Button::L2) {
        mCounter = Gui::Config::kGlanceScreenTimeout;
        menu.selectNext();
    }

    if (key == Gui::Config::Button::R1) {
        if (menu.isNotificationSelected()) {
            application().gotoPhoneNotificationListScreenNoTransition();
        } else if (const uint32_t pid = menu.selectedAppPid()) {
            mCounter = Gui::Config::kGlanceScreenTimeout;
            presenter->appStart(pid);
        }
        menu.selectNextLastActivity();
    }

    if (key == Gui::Config::Button::R2) {
        application().gotoHomeScreenNoTransition();
    }
}

void GlancesView::handleTickEvent()
{
    menu.tickScrollFx();

    // A list that came in during a scroll, now that the wheel has settled.
    menu.applyPendingList();

    if (mCounter > 0) {
        mCounter--;
    }
    if (mCounter == 0) {
        application().gotoHomeScreenNoTransition();
    }

    if (mGlanceUpdCounter % GUI_CONFIG_MS_2_TICKS(1000) == 0) {
        presenter->requestGlanceList();
    }
    mGlanceUpdCounter++;
}
