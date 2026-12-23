#include <gui/phonenotificationdetails_screen/PhoneNotificationDetailsView.hpp>

namespace {
// How long "Clear?" waits for the second press.
constexpr uint16_t skClearArmTicks = GUI_CONFIG_MS_2_TICKS(4000);
} // namespace

PhoneNotificationDetailsView::PhoneNotificationDetailsView()
{

}

void PhoneNotificationDetailsView::setupScreen()
{
    PhoneNotificationDetailsViewBase::setupScreen();
    buttons.setL1(Buttons::NONE);
    buttons.setL2(Buttons::NONE);
    buttons.setR1(Buttons::NONE);
    buttons.setR2(Buttons::NONE);

    mIconId = Bitmap::dynamicBitmapCreateExternal(NotifApps::kIconWH,
            NotifApps::kIconWH, mIconPixels, Bitmap::ABGR2222);
    appIcon.setXY(102, 4);
    if (mIconId != BITMAP_INVALID) {
        appIcon.setBitmap(Bitmap(mIconId));
    }
    appIcon.setVisible(false);
    add(appIcon);
}

void PhoneNotificationDetailsView::tearDownScreen()
{
    if (mIconId != BITMAP_INVALID) {
        Bitmap::dynamicBitmapDelete(mIconId);
        mIconId = BITMAP_INVALID;
    }
    PhoneNotificationDetailsViewBase::tearDownScreen();
}

void PhoneNotificationDetailsView::setNotification(std::shared_ptr<PhoneNotification> notification)
{
    if (notification == nullptr) {
        return;
    }

    mNotification = notification;

    setCategoryStyle(mNotification->getCategory());

    NotifApps::SanitizeUtf8(mNotification->getTitle().c_str(), mUtf8Title, sizeof(mUtf8Title));
    Unicode::fromUTF8(reinterpret_cast<const uint8_t *>(mUtf8Title), titleBuffer, TITLE_SIZE);
    titleBuffer[TITLE_SIZE - 1] = 0; // ensure string termination
    title.invalidate();

    switch (mNotification->getCategory()) {
        case PhoneNotification::Category::ACTIVE_CALL:
            body.setContent(T_TEXT_ACTIVE_CALL);
            break;
        case PhoneNotification::Category::INCOMING_CALL:
            body.setContent(T_TEXT_INCOMING_CALL);
            break;
        case PhoneNotification::Category::MISSED_CALL:
            body.setContent(T_TEXT_MISSED_CALL);
            break;
        case PhoneNotification::Category::EMAIL:
        case PhoneNotification::Category::MESSAGE:
        case PhoneNotification::Category::UNSPECIFIED:
        default: {
            const size_t subLen = NotifApps::SanitizeUtf8(mNotification->getSubTitle().c_str(), mUtf8Sub, sizeof(mUtf8Sub));
            const size_t msgLen = NotifApps::SanitizeUtf8(mNotification->getMsg().c_str(), mUtf8Msg, sizeof(mUtf8Msg));
            const auto *sub = reinterpret_cast<const uint8_t *>(mUtf8Sub);
            const auto *msg = reinterpret_cast<const uint8_t *>(mUtf8Msg);
            if (subLen > 0 && msgLen > 0) {
                body.setContent(sub, msg);
            } else if (subLen > 0) {
                body.setContent(sub, nullptr);
            } else if (msgLen > 0) {
                body.setContent(nullptr, msg);
            }
            break;
        }
    }

    sideBarSmall.setCount(body.getNumberOfItems());

    updateScroll();
}

void PhoneNotificationDetailsView::handleTickEvent()
{
    // Exit if there in nothing to show
    if (mNotification == nullptr) {
        presenter->exit();
        return;
    }

    // An unanswered "Clear?" goes back to the sender's name.
    if (mClearArmed > 0 && --mClearArmed == 0) {
        armClear(false);
    }
}

void PhoneNotificationDetailsView::armClear(bool on)
{
    mClearArmed = on ? skClearArmTicks : 0;
    if (on) {
        Unicode::strncpy(titleBuffer, "Clear? Press again", TITLE_SIZE);
    } else {
        Unicode::fromUTF8(reinterpret_cast<const uint8_t *>(mUtf8Title), titleBuffer, TITLE_SIZE);
    }
    titleBuffer[TITLE_SIZE - 1] = 0;
    title.invalidate();
    buttons.setR1(on ? Buttons::RED : Buttons::AMBER);
}

void PhoneNotificationDetailsView::handleKeyEvent(uint8_t key)
{
    // Exit if there in nothing to show
    if (mNotification == nullptr) {
        presenter->exit();
        return;
    }

    // Clearing takes two presses of R1: it also removes the notification
    // from the phone, and R1 is the button that opened this screen.
    if (key == Gui::Config::Button::R1) {
        if (mClearArmed > 0) {
            presenter->negAction(mNotification);
            presenter->exit();
        } else {
            armClear(true);
        }
        return;
    }
    if (mClearArmed > 0) {
        armClear(false);
    }

    if (key == Gui::Config::Button::L1) {
        body.selectPrev();
        updateScroll();
    }

    if (key == Gui::Config::Button::L2) {
        body.selectNext();
        updateScroll();
    }

    if (key == Gui::Config::Button::R2) {
        // Back; the notification stays on the list until it is cleared here,
        // with "Clear All", or on the phone.
        presenter->exit();
    }
}

void PhoneNotificationDetailsView::setCategoryStyle(PhoneNotification::Category category)
{
    imageCallMissed.setVisible(false);
    imageEmail.setVisible(false);
    imageMessage.setVisible(false);

    // Same source-app icon as the full-screen popup, in place of the
    // category icon.
    if (mIconId != BITMAP_INVALID && mNotification) {
        const NotifApps::Identity id = NotifApps::Resolve(mNotification->getAppId(), category);
        NotifApps::ComposeIcon(id, mIconPixels);
        appIcon.setVisible(true);
        appIcon.invalidate();
        imageCallMissed.invalidate();
        imageEmail.invalidate();
        imageMessage.invalidate();
        return;
    }

    switch (category) {
        case PhoneNotification::Category::ACTIVE_CALL:
        case PhoneNotification::Category::INCOMING_CALL:
            break;
        case PhoneNotification::Category::MISSED_CALL:
            imageCallMissed.setVisible(true);
            break;
        case PhoneNotification::Category::EMAIL:
            imageEmail.setVisible(true);
            break;
        case PhoneNotification::Category::MESSAGE:
        case PhoneNotification::Category::UNSPECIFIED:
        default:
            imageMessage.setVisible(true);
            break;
    }

    imageCallMissed.invalidate();
    imageEmail.invalidate();
    imageMessage.invalidate();
}

void PhoneNotificationDetailsView::updateScroll()
{
    if (body.getNumberOfItems() > 1) {
        ellipsisUp.setVisible(body.getSelectedItem() > 0);
        ellipsisUp.invalidate();
        ellipsisDown.setVisible(body.getSelectedItem() < (body.getNumberOfItems() - 1));
        ellipsisDown.invalidate();
    }

    //sideBarSmall.animateToId(body.getSelectedItem(), Gui::Config::kMenuAnimationSteps);
    sideBarSmall.setActiveId(body.getSelectedItem());

    if (!mNotification->isRead()) {
        if (body.getSelectedItem() == (body.getNumberOfItems() - 1)) {
            mNotification->markAsRead();
        }
    }
    buttons.setR1(mClearArmed > 0 ? Buttons::RED : Buttons::AMBER);
    buttons.setR2(Buttons::WHITE);
}
