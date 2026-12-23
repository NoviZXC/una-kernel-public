#include <gui/phonenotification_screen/PhoneNotificationView.hpp>
#include <touchgfx/Color.hpp>
#include <cstdio>

namespace {
// Full-screen message layout on the 240x240 round display. The text column
// (x 35..205) stays clear of the button hints on both edges, and five body
// lines still fit inside the circle at the bottom.
constexpr int16_t kTextX = 35;
constexpr int16_t kTextW = 170;
constexpr int16_t kIconX = 102;
constexpr int16_t kIconY = 6;
constexpr int16_t kAppLineY = 42;
constexpr int16_t kTitleY = 68;
constexpr int16_t kBodyY = 92;
constexpr int16_t kBodyLines = 5;
constexpr int16_t kLineSpacing = -2;
constexpr int16_t kLineH = 24 + kLineSpacing;  // Montserrat 18: 24 px font height
} // namespace

PhoneNotificationView::PhoneNotificationView()
{

}

void PhoneNotificationView::setupScreen()
{
    PhoneNotificationViewBase::setupScreen();

    body.setWildcard(bodyFullBuffer);

    mIconId = Bitmap::dynamicBitmapCreateExternal(NotifApps::kIconWH,
            NotifApps::kIconWH, mIconPixels, Bitmap::ABGR2222);
    appIcon.setXY(kIconX, kIconY);
    if (mIconId != BITMAP_INVALID) {
        appIcon.setBitmap(Bitmap(mIconId));
    }
    appIcon.setVisible(false);
    add(appIcon);

    appLine.setPosition(40, kAppLineY, 160, 24);
    appLine.setColor(touchgfx::Color::getColorFromRGB(170, 170, 170));
    appLine.setLinespacing(0);
    appLine.setWideTextAction(WIDE_TEXT_WORDWRAP_ELLIPSIS);
    appLine.setWildcard(appLineBuffer);
    appLine.setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_SEMIBOLD_18));
    appLine.setVisible(false);
    add(appLine);
}

void PhoneNotificationView::tearDownScreen()
{
    if (mIconId != BITMAP_INVALID) {
        Bitmap::dynamicBitmapDelete(mIconId);
        mIconId = BITMAP_INVALID;
    }
    PhoneNotificationViewBase::tearDownScreen();
}

void PhoneNotificationView::fillSourceApp()
{
    const NotifApps::Identity id = NotifApps::Resolve(mNotification->getAppId(),
            mNotification->getCategory());

    NotifApps::ComposeIcon(id, mIconPixels);
    appIcon.invalidate();

    const std::tm ts = mNotification->getTimestamp();
    if (id.name != nullptr) {
        std::snprintf(mUtf8, sizeof(mUtf8), "%s \xC2\xB7 %02u:%02u", id.name,
                (unsigned)ts.tm_hour, (unsigned)ts.tm_min);
    } else {
        std::snprintf(mUtf8, sizeof(mUtf8), "%02u:%02u",
                (unsigned)ts.tm_hour, (unsigned)ts.tm_min);
    }
    Unicode::fromUTF8(reinterpret_cast<const uint8_t *>(mUtf8), appLineBuffer, APPLINE_SIZE);
    appLineBuffer[APPLINE_SIZE - 1] = 0;
    appLine.invalidate();
}

void PhoneNotificationView::setNotification(std::shared_ptr<PhoneNotification> notification)
{
    if (notification == nullptr) {
        return;
    }

    if (mNotification != notification) {
        if (mNotification) {
            if (!isHigherPriority(notification->getCategory(), mNotification->getCategory())) {
                return;
            }
        }

        presenter->play();
        mNotification = notification;
    }

    mNotification->markAsShown();
    mCounter = skTimeout;

    setCategoryStyle(mNotification->getCategory());

    NotifApps::SanitizeUtf8(mNotification->getTitle().c_str(), mUtf8, sizeof(mUtf8));
    Unicode::fromUTF8(reinterpret_cast<const uint8_t *>(mUtf8), titleBuffer, TITLE_SIZE);
    titleBuffer[TITLE_SIZE - 1] = 0; // ensure string termination
    title.invalidate();

    fillSourceApp();

    Unicode::snprintf(timeBuffer, TIME_SIZE, "%02u:%02u", mNotification->getTimestamp().tm_hour, mNotification->getTimestamp().tm_min);
    time.invalidate();

    switch (mNotification->getCategory()) {
        case PhoneNotification::Category::ACTIVE_CALL:
            fillActiveCallTime();
            break;
        case PhoneNotification::Category::INCOMING_CALL:
            Unicode::snprintf(bodyFullBuffer, BODY_FULL_SIZE, "%s", touchgfx::TypedText(T_TEXT_INCOMING_CALL).getText());
            break;
        case PhoneNotification::Category::MISSED_CALL:
            Unicode::snprintf(bodyFullBuffer, BODY_FULL_SIZE, "%s", touchgfx::TypedText(T_TEXT_MISSED_CALL).getText());
            break;
        case PhoneNotification::Category::EMAIL:
        case PhoneNotification::Category::MESSAGE:
        case PhoneNotification::Category::UNSPECIFIED:
        default: {
            // Subtitle (e-mail subject, group name) on its own line, then as
            // much of the message as fits; the text area ends with an
            // ellipsis when there is more, and R1 opens the full text.
            size_t len = 0;
            if (!mNotification->getSubTitle().empty()) {
                len = NotifApps::SanitizeUtf8(mNotification->getSubTitle().c_str(), mUtf8, sizeof(mUtf8) / 2);
                if (len > 0 && len + 1 < sizeof(mUtf8)) {
                    mUtf8[len++] = '\n';
                    mUtf8[len] = 0;
                }
            }
            NotifApps::SanitizeUtf8(mNotification->getMsg().c_str(), &mUtf8[len], sizeof(mUtf8) - len);
            Unicode::fromUTF8(reinterpret_cast<const uint8_t *>(mUtf8), bodyFullBuffer, BODY_FULL_SIZE);
            break;
        }
    }

    bodyFullBuffer[BODY_FULL_SIZE - 1] = 0; // ensure string termination
    body.invalidate();
}

void PhoneNotificationView::removed(uint32_t uid, bool all)
{
    if (all || (mNotification != nullptr && mNotification->getUid() == uid)) {

        if (mNotification != nullptr) { 
            mNotification->markAsRead();
        }
        presenter->close();
    }
}

uint32_t PhoneNotificationView::getUid()
{
    if (mNotification != nullptr) {
        return mNotification->getUid();
    }
    return 0;
}

bool PhoneNotificationView::isCall()
{
    if (mNotification != nullptr) {
        return mNotification->getCategory() == PhoneNotification::Category::ACTIVE_CALL ||
            mNotification->getCategory() == PhoneNotification::Category::INCOMING_CALL;
    }
    return false;
}

void PhoneNotificationView::handleTickEvent()
{
    if (mNotification == nullptr) {
        presenter->close();
        return;
    }

    if (mNotification->getCategory() == PhoneNotification::Category::ACTIVE_CALL) {
        fillActiveCallTime();
    } else if (mNotification->getCategory() == PhoneNotification::Category::INCOMING_CALL) {
        if (mIncominCallCounter > 0) {
            mIncominCallCounter--;
        }
        if (mIncominCallCounter == 0) {
            // Restart notification sound/vibro
            mIncominCallCounter = skIncominCallPeriod;
            presenter->play();
        }
    } else {
        if (mCounter > 0) {
            mCounter--;
        }
        if (mCounter == 0) {
            presenter->close();
        }
    }
}

void PhoneNotificationView::handleKeyEvent(uint8_t key)
{
    if (mNotification == nullptr) {
        presenter->close();
        return;
    }

    if (key == Gui::Config::Button::L1) {

    }

    if (key == Gui::Config::Button::L2) {
        if (mNotification->getCategory() == PhoneNotification::Category::INCOMING_CALL) {
            mNotification->markAsRead();
            presenter->negAction(mNotification);
        }
    }

    if (key == Gui::Config::Button::R1) {
        if (mNotification->getCategory() == PhoneNotification::Category::ACTIVE_CALL) { 
            mNotification->markAsRead();
            presenter->negAction(mNotification);
        } else if (mNotification->getCategory() == PhoneNotification::Category::INCOMING_CALL) {
            mNotification->markAsRead();
            presenter->posAction(mNotification);
            presenter->stopPlay();
        } else {
            // Read details
            presenter->setDetailsUid(mNotification->getUid());
            application().gotoPhoneNotificationDetailsScreenNoTransition();
        }
    }

    if (key == Gui::Config::Button::R2) {
        if (mNotification->getCategory() == PhoneNotification::Category::ACTIVE_CALL) {
            // Do nothing
        } else if (mNotification->getCategory() == PhoneNotification::Category::INCOMING_CALL) {
            // Mute
            mNotification->markAsRead();
            presenter->stopPlay();
        } else {
            // Hide message
            presenter->close();
        }
    }
}

void PhoneNotificationView::setCategoryStyle(PhoneNotification::Category category)
{ 
    buttons.setL1(Buttons::NONE);
    buttons.setL2(Buttons::NONE);
    buttons.setR1(Buttons::NONE);
    buttons.setR2(Buttons::NONE);

    labelMute.setVisible(false);
    labelDecline.setVisible(false);
    labelEndCall.setVisible(false);
    labelAnswer.setVisible(false);

    imageCallActive.setVisible(false);
    imageCallIncoming.setVisible(false);
    imageCallMissed.setVisible(false);
    imageEmail.setVisible(false);
    imageMessage.setVisible(false);

    time.setVisible(false);

    // Calls keep the strip layout generated by TouchGFX Designer.
    background.setVisible(true);
    appIcon.setVisible(false);
    appLine.setVisible(false);
    background.invalidate();
    title.invalidate();     // old area, before it moves
    body.invalidate();

    title.setPosition(20, 94, 200, 23);
    title.setColor(touchgfx::Color::getColorFromRGB(192, 192, 192));
    title.setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_SEMIBOLD_18));
    body.setPosition(20, 122, 200, 22);
    body.setLinespacing(0);
    body.setColor(touchgfx::Color::getColorFromRGB(192, 192, 192));
    body.setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_ITALIC_18));


    switch (category) {
        case PhoneNotification::Category::ACTIVE_CALL:
            buttons.setR1(Buttons::RED);
            labelEndCall.setVisible(true);

            time.setVisible(true);

            imageCallActive.setVisible(true);

            title.setX(75);
            title.setWidth(145);
            title.setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_SEMIBOLD_18_L));
            body.setX(75);
            body.setWidth(145);
            body.setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_ITALIC_18_L));
            break;
        case PhoneNotification::Category::INCOMING_CALL:
            buttons.setR1(Buttons::AMBER);
            labelAnswer.setVisible(true);

            buttons.setR2(Buttons::WHITE);
            labelMute.setVisible(true);

            buttons.setL2(Buttons::RED);
            labelDecline.setVisible(true);

            time.setVisible(true);

            imageCallIncoming.setVisible(true);

            title.setX(75);
            title.setWidth(145);
            title.setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_SEMIBOLD_18_L));
            body.setX(75);
            body.setWidth(145);
            body.setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_ITALIC_18_L));
            break;
        case PhoneNotification::Category::MISSED_CALL:
        case PhoneNotification::Category::EMAIL:
        case PhoneNotification::Category::MESSAGE:
        case PhoneNotification::Category::UNSPECIFIED:
        default:
            buttons.setR1(Buttons::AMBER);
            buttons.setR2(Buttons::WHITE);

            // Full screen: source app icon and line on top, sender, then up
            // to five lines of message.
            background.setVisible(false);
            appLine.setVisible(true);
            if (mIconId != BITMAP_INVALID) {
                appIcon.setVisible(true);
            } else {
                // No free dynamic bitmap slot: fall back to the category icon.
                imageMessage.setVisible(category != PhoneNotification::Category::EMAIL &&
                        category != PhoneNotification::Category::MISSED_CALL);
                imageEmail.setVisible(category == PhoneNotification::Category::EMAIL);
                imageCallMissed.setVisible(category == PhoneNotification::Category::MISSED_CALL);
                imageMessage.setY(kIconY);
                imageEmail.setY(kIconY);
                imageCallMissed.setY(kIconY);
            }

            title.setPosition(kTextX, kTitleY, kTextW, 24);
            title.setColor(touchgfx::Color::getColorFromRGB(255, 255, 255));
            title.setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_SEMIBOLD_18_L));
            body.setPosition(kTextX, kBodyY, kTextW, kBodyLines * kLineH + 2);
            body.setLinespacing(kLineSpacing);
            body.setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_SEMIBOLD_18_L));
            break;
    }

    background.invalidate();
    appIcon.invalidate();
    appLine.invalidate();


    labelMute.invalidate();
    labelDecline.invalidate();
    labelEndCall.invalidate();
    labelAnswer.invalidate();

    imageCallActive.invalidate();
    imageCallIncoming.invalidate();
    imageCallMissed.invalidate();
    imageEmail.invalidate();
    imageMessage.invalidate();

    time.invalidate();

    title.invalidate();
    body.invalidate();
}

void PhoneNotificationView::fillActiveCallTime()
{
    uint32_t timePass = presenter->getTimePassMs(mNotification->getRxTimeMs()) / 1000;
    uint16_t h = 0;
    uint8_t m = 0;
    uint8_t s = 0;
    Gui::Utils::sec2hms(timePass, h, m, s);

    if (h > 0) {
        Unicode::snprintf(bodyFullBuffer, BODY_FULL_SIZE, "%u:%02u:%02u", h, m, s);
    } else {
        Unicode::snprintf(bodyFullBuffer, BODY_FULL_SIZE, "%u:%02u", m, s);
    }
    bodyFullBuffer[BODY_FULL_SIZE - 1] = 0; // ensure string termination
    body.invalidate();
}

bool PhoneNotificationView::isHigherPriority(PhoneNotification::Category n, PhoneNotification::Category o)
{
    switch (n) { 
        case PhoneNotification::Category::ACTIVE_CALL:
            return true;
            break;
        case PhoneNotification::Category::INCOMING_CALL:
            return o != PhoneNotification::Category::INCOMING_CALL; // Discard new incoming call
            break;
        case PhoneNotification::Category::MISSED_CALL:
        case PhoneNotification::Category::EMAIL:
        case PhoneNotification::Category::MESSAGE:
        case PhoneNotification::Category::UNSPECIFIED:
            return (o != PhoneNotification::Category::ACTIVE_CALL && o != PhoneNotification::Category::INCOMING_CALL);
            break;
    }
    return false;
}
