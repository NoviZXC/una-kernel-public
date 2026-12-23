#ifndef MENUGLANCESCENTERITEMNOTIFICATION_HPP
#define MENUGLANCESCENTERITEMNOTIFICATION_HPP

#include <gui_generated/containers/MenuGlancesCenterItemNotificationBase.hpp>
#include <touchgfx/widgets/Image.hpp>
#include <touchgfx/widgets/TextAreaWithWildcard.hpp>
#if !defined(SIMULATOR)
#include "NotificationApps.hpp"
#else // defined(SIMULATOR)
#include "../../../../Libs/Header/Components/Shared/NotificationApps.hpp"
#endif // defined(SIMULATOR)

/**
 * The Notifications glance: under its title, the newest notification -- the
 * icon of its app and who sent it -- and "+N" for how many more are waiting
 * on the list; "None" when there are none.
 */
class MenuGlancesCenterItemNotification : public MenuGlancesCenterItemNotificationBase
{
public:
    MenuGlancesCenterItemNotification();
    virtual ~MenuGlancesCenterItemNotification();

    virtual void initialize();

    /**
     * @param count:  notifications on the list.
     * @param latest: the newest of them; nullptr when count is 0.
     */
    void setLatest(uint32_t count, const std::shared_ptr<PhoneNotification> &latest);

protected:
    static const uint16_t SENDER_SIZE = 40;
    static const uint16_t MORE_SIZE = 6;
    touchgfx::Image icon;
    touchgfx::TextAreaWithOneWildcard sender;
    touchgfx::Unicode::UnicodeChar senderBuffer[SENDER_SIZE] {};
    touchgfx::TextAreaWithOneWildcard more;
    touchgfx::Unicode::UnicodeChar moreBuffer[MORE_SIZE] {};
    uint8_t mIconPixels[NotifApps::kIconSmallWH * NotifApps::kIconSmallWH] {};
    touchgfx::BitmapId mIconId = touchgfx::BITMAP_INVALID;
};

#endif // MENUGLANCESCENTERITEMNOTIFICATION_HPP
