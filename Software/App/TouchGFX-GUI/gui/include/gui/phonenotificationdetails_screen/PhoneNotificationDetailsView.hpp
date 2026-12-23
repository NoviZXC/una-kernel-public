#ifndef PHONENOTIFICATIONDETAILSVIEW_HPP
#define PHONENOTIFICATIONDETAILSVIEW_HPP

#include <gui_generated/phonenotificationdetails_screen/PhoneNotificationDetailsViewBase.hpp>
#include <gui/phonenotificationdetails_screen/PhoneNotificationDetailsPresenter.hpp>
#include <touchgfx/widgets/Image.hpp>
#include "NotificationApps.hpp"

class PhoneNotificationDetailsView : public PhoneNotificationDetailsViewBase
{
public:
    PhoneNotificationDetailsView();
    virtual ~PhoneNotificationDetailsView() {}
    virtual void setupScreen();
    virtual void tearDownScreen();

    void setNotification(std::shared_ptr<PhoneNotification> notification);

protected:
    std::shared_ptr<PhoneNotification> mNotification;
    int16_t mScrollSteps = 0;

    virtual void handleTickEvent() override;
    virtual void handleKeyEvent(uint8_t key) override;

    void setCategoryStyle(PhoneNotification::Category category);
    void updateScroll();

    touchgfx::Image appIcon;
    uint8_t mIconPixels[NotifApps::kIconWH * NotifApps::kIconWH] {};
    touchgfx::BitmapId mIconId = touchgfx::BITMAP_INVALID;

    char mUtf8Title[256] {};
    char mUtf8Sub[512] {};
    char mUtf8Msg[1024] {};
};

#endif // PHONENOTIFICATIONDETAILSVIEW_HPP
