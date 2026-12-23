#ifndef MENUNOTIFICATIONITEMSELECTED_HPP
#define MENUNOTIFICATIONITEMSELECTED_HPP

#include <gui_generated/containers/MenuNotificationItemSelectedBase.hpp>

class MenuNotificationItemSelected : public MenuNotificationItemSelectedBase
{
public:
    MenuNotificationItemSelected();
    virtual ~MenuNotificationItemSelected() {}

    virtual void initialize();

    void imageCallActiveSetVisible(bool vis);
    void imageCallMissedSetVisible(bool vis);
    void imageCallIncomingSetVisible(bool vis);
    void imageEmailSetVisible(bool vis);
    void imageMessageSetVisible(bool vis);
    void textClearAllSetVisible(bool vis);

    void textInfoSetVisible(bool vis);

    /// Settings > Clock > Time format: true writes the time as "4:05p".
    void set12Hour(bool on) { m12Hour = on; }

    void setContent(const uint8_t *titleMsg, TypedTextId subtitleId, const touchgfx::Unicode::UnicodeChar *dayMsg, uint8_t h, uint8_t m);
    void setContent(const uint8_t *titleMsg, const uint8_t *subtitleMsg, const touchgfx::Unicode::UnicodeChar *dayMsg, uint8_t h, uint8_t m);

protected:
    void setTimeOfDay(uint8_t h, uint8_t m);

    bool m12Hour = false;
    int16_t mTimeX = 0;     // generated geometry, for the 24-hour format
    int16_t mTimeW = 0;
    int16_t mBodyW = 0;
    // The generated buffer holds "16:05"; "12:05p" needs one more.
    static const uint16_t TIME_FULL_SIZE = 8;
    touchgfx::Unicode::UnicodeChar timeFullBuffer[TIME_FULL_SIZE] {};
};

#endif // MENUNOTIFICATIONITEMSELECTED_HPP
