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
    // Where the designer puts the text area, to go back to after the
    // two-line "Waiting for connection" has resized it.
    static constexpr int16_t kTextX = 47;
    static constexpr int16_t kTextY = 160;
    static constexpr int16_t kTextWidth = 147;
    static constexpr int16_t kTextHeight = 33;

    virtual void handleKeyEvent(uint8_t key) override;
};

#endif // TOPMENUFINDVIEW_HPP
