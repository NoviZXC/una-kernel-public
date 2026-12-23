#ifndef PHONENOTIFICATIONVIEW_HPP
#define PHONENOTIFICATIONVIEW_HPP

#include <gui_generated/phonenotification_screen/PhoneNotificationViewBase.hpp>
#include <gui/phonenotification_screen/PhoneNotificationPresenter.hpp>
#include <touchgfx/widgets/Image.hpp>
#include <touchgfx/widgets/TextAreaWithWildcard.hpp>
#include "NotificationApps.hpp"

class PhoneNotificationView : public PhoneNotificationViewBase
{
public:
    PhoneNotificationView();
    virtual ~PhoneNotificationView() {}
    virtual void setupScreen();
    virtual void tearDownScreen();

    void setNotification(std::shared_ptr<PhoneNotification> notification);

    void removed(uint32_t uid, bool all);
    uint32_t getUid();
    bool isCall();

protected:
    // Full-screen messages carry up to six lines, so they stay a little
    // longer than the old one-line strip did (5 s).
    static const uint16_t skTimeout = GUI_CONFIG_MS_2_TICKS(8 * 1000);
    uint16_t mCounter = skTimeout;
    std::shared_ptr<PhoneNotification> mNotification;

    static const uint16_t skIncominCallPeriod = GUI_CONFIG_MS_2_TICKS(2 * 1000);
    uint16_t mIncominCallCounter = skIncominCallPeriod;

    virtual void handleTickEvent() override;
    virtual void handleKeyEvent(uint8_t key) override;

    void setCategoryStyle(PhoneNotification::Category category);
    void fillActiveCallTime();
    bool isHigherPriority(PhoneNotification::Category n, PhoneNotification::Category o);

    /// Fills the app line ("WhatsApp · 21:34") and composes the app icon.
    void fillSourceApp();

    // Full-screen layout: source app icon and line, added on top of the
    // generated widgets so the TouchGFX Designer project stays untouched.
    touchgfx::Image appIcon;
    touchgfx::TextAreaWithOneWildcard appLine;
    static const uint16_t APPLINE_SIZE = 40;
    touchgfx::Unicode::UnicodeChar appLineBuffer[APPLINE_SIZE] {};

    // Replaces the generated 100-character body buffer: five lines of text
    // need more room than the one-line strip did.
    static const uint16_t BODY_FULL_SIZE = 260;
    touchgfx::Unicode::UnicodeChar bodyFullBuffer[BODY_FULL_SIZE] {};

    uint8_t mIconPixels[NotifApps::kIconWH * NotifApps::kIconWH] {};
    touchgfx::BitmapId mIconId = touchgfx::BITMAP_INVALID;

    char mUtf8[1024] {};    ///< Scratch for sanitised UTF-8.
};

#endif // PHONENOTIFICATIONVIEW_HPP
