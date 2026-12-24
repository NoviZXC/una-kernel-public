#ifndef GLANCESVIEW_HPP
#define GLANCESVIEW_HPP

#include <gui_generated/glances_screen/GlancesViewBase.hpp>
#include <gui/glances_screen/GlancesPresenter.hpp>

class GlancesView : public GlancesViewBase
{
public:
    GlancesView();
    virtual ~GlancesView() {}
    virtual void setupScreen();
    virtual void tearDownScreen();

    /// The selected item by identity (App::GlanceListOrder), not by place.
    void selectGlance(uint32_t id);
    /// For the next visit: the selected item, or the one selectGlance() asked
    /// for if no list has had it yet (MenuGlances::getGlanceToRemember()).
    uint32_t getSelectedGlance();

    void setNotifications(uint32_t count, const std::shared_ptr<PhoneNotification> &latest);
    void updAppList(const App::GlanceListRef &list);
    void setUtilityApps(const std::shared_ptr<std::vector<App::Item>> &apps);

    /// The list kept from the last visit, drawn as the screen opens.
    void showKeptList(const App::GlanceListRef &list);
protected:
    virtual void handleKeyEvent(uint8_t key) override;

    uint16_t mCounter = Gui::Config::kGlanceScreenTimeout;
    uint16_t mGlanceUpdCounter = GUI_CONFIG_MS_2_TICKS(950); // first update will be in 50ms
    virtual void handleTickEvent() override;
};

#endif // GLANCESVIEW_HPP
