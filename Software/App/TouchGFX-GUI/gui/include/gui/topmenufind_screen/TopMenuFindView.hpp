#ifndef TOPMENUFINDVIEW_HPP
#define TOPMENUFINDVIEW_HPP

#include <gui_generated/topmenufind_screen/TopMenuFindViewBase.hpp>
#include <gui/topmenufind_screen/TopMenuFindPresenter.hpp>

class TopMenuFindView : public TopMenuFindViewBase
{
public:
    TopMenuFindView();
    virtual ~TopMenuFindView() {}
    virtual void setupScreen();
    virtual void tearDownScreen();

    /**
     * @brief   Show whether the alert is reaching a phone.
     * @param   phoneReached: 'true' shows "RINGING", 'false' shows that the
     *          watch is waiting for a phone to connect.
     */
    void setPhoneReached(bool phoneReached);

protected:
    // Where the designer puts the text area, read once the base class has laid
    // the screen out, so that moving it in the designer moves both layouts.
    touchgfx::Rect mDesignerTextRect;

    virtual void handleKeyEvent(uint8_t key) override;
};

#endif // TOPMENUFINDVIEW_HPP
