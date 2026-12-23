#include <gui/phonenotification_screen/PhoneNotificationView.hpp>
#include <touchgfx/Color.hpp>
#include <cstdio>
#include <cstring>

namespace {
// Full-screen message layout on the 240x240 round display. The text column
// (x 35..205) stays clear of the button hints on both edges, and five body
// lines still fit inside the circle at the bottom.
constexpr int16_t kTextX = 35;
constexpr int16_t kTextW = 170;
// Same order as the official details screen: icon on top, sender, then the
// text; the app and time sit under the sender, quieter.
constexpr int16_t kIconX = 102;
constexpr int16_t kIconY = 8;
constexpr int16_t kTitleY = 46;
constexpr int16_t kAppLineY = 70;
constexpr int16_t kRuleY = 97;      // short accent-coloured rule under the app line
constexpr int16_t kBodyY = 102;
constexpr int16_t kBodyLines = 4;
constexpr int16_t kLineSpacing = -2;
constexpr int16_t kLineH = 24 + kLineSpacing;  // Montserrat 18: 24 px font height
constexpr int16_t kBodyH = kBodyLines * kLineH + 2;
// A press scrolls three lines: the last line seen stays on screen.
constexpr int16_t kScrollStep = (kBodyLines - 1) * kLineH;
// Scroll bar right of the text column, inside the circle at that height.
constexpr int16_t kScrollBarX = kTextX + kTextW + 4;
constexpr int16_t kScrollThumbMinH = 10;

// Calls: the call picture (or the app's icon for app calls) on top, the
// caller large, then what kind of call and, once answered, how long.
constexpr int16_t kCallImageX = 95;     // 50 px official call images
constexpr int16_t kCallImageY = 10;
constexpr int16_t kCallIconY = 16;      // 36 px app icon, same centre
constexpr int16_t kCallerY = 80;
constexpr int16_t kCallStatusY = 116;
constexpr int16_t kCallTimerY = 138;

// List layout. Rows sit around the selection, which stays in the middle of
// the dial; each row is inset to follow the circle.
constexpr int16_t kHeaderY = 10;
constexpr int16_t kRowH = 30;
constexpr int16_t kSelY = 98;       // selected row: sender + two lines
constexpr int16_t kSelH = 78;
struct RowGeom { int16_t y; int16_t iconX; int16_t textX; int16_t textW; };
// Slots 0,1 above the selection, 3,4 below; slot 2 is the selected row
// (its icon sits before the sender, the snippet spans the text column).
constexpr RowGeom kRows[5] = {
    {kSelY - 2 * kRowH - 2,     40, 70, 130},
    {kSelY - kRowH - 1,         30, 60, 150},
    {kSelY + 4,                 kTextX, kTextX + 30, kTextW - 30},
    {kSelY + kSelH + 2,         34, 64, 146},
    {kSelY + kSelH + kRowH + 2, 60, 90, 92},
};

// Shown under the app name while the content is private. Montserrat 18 has
// the glyphs; there is no TouchGFX text for it yet.
constexpr const char *kPrivateHint = "Turn your wrist or press to read";

bool isAscii(const char *s)
{
    for (; *s; ++s) {
        if (static_cast<uint8_t>(*s) >= 0x80) {
            return false;
        }
    }
    return true;
}

touchgfx::colortype accentColor(const NotifApps::Color2 &c)
{
    return touchgfx::Color::getColorFromRGB(c.r * 85, c.g * 85, c.b * 85);
}
} // namespace

PhoneNotificationView::PhoneNotificationView()
{

}

void PhoneNotificationView::setupScreen()
{
    PhoneNotificationViewBase::setupScreen();

    body.setWildcard(bodyFullBuffer);
    time.setWildcard(callTimeBuffer);   // room for h:mm:ss

    // The body goes into a clipping window, in its place among the
    // generated widgets, so a long message can move up inside it.
    remove(body);
    bodyClip.setPosition(0, 0, HAL::DISPLAY_WIDTH, HAL::DISPLAY_HEIGHT);
    bodyClip.add(body);
    insert(&buttons, bodyClip);

    scrollTrack.setPosition(kScrollBarX, kBodyY, 2, kBodyH);
    scrollTrack.setColor(touchgfx::Color::getColorFromRGB(85, 85, 85));
    scrollTrack.setVisible(false);
    add(scrollTrack);
    scrollThumb.setPosition(kScrollBarX, kBodyY, 2, kBodyH);
    scrollThumb.setColor(touchgfx::Color::getColorFromRGB(255, 255, 255));
    scrollThumb.setVisible(false);
    add(scrollThumb);

    mIconId = Bitmap::dynamicBitmapCreateExternal(NotifApps::kIconWH,
            NotifApps::kIconWH, mIconPixels, Bitmap::ABGR2222);
    appIcon.setXY(kIconX, kIconY);
    if (mIconId != BITMAP_INVALID) {
        appIcon.setBitmap(Bitmap(mIconId));
    }
    appIcon.setVisible(false);
    add(appIcon);

    appLine.setPosition(kTextX, kAppLineY, kTextW, 24);
    appLine.setColor(touchgfx::Color::getColorFromRGB(128, 128, 128));
    appLine.setLinespacing(0);
    appLine.setWideTextAction(WIDE_TEXT_WORDWRAP_ELLIPSIS);
    appLine.setWildcard(appLineBuffer);
    appLine.setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_ITALIC_18));
    appLine.setVisible(false);
    add(appLine);

    accentRule.setPosition(108, kRuleY, 24, 2);
    accentRule.setVisible(false);
    add(accentRule);

    // List mode
    listHeader.setPosition(40, kHeaderY, 160, 24);
    listHeader.setColor(touchgfx::Color::getColorFromRGB(170, 170, 170));
    listHeader.setWideTextAction(WIDE_TEXT_WORDWRAP_ELLIPSIS);
    listHeader.setWildcard(listHeaderBuffer);
    listHeader.setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_SEMIBOLD_18));
    listHeader.setVisible(false);
    add(listHeader);

    selRuleTop.setPosition(30, kSelY - 1, 180, 1);
    selRuleTop.setColor(touchgfx::Color::getColorFromRGB(85, 85, 85));
    selRuleTop.setVisible(false);
    add(selRuleTop);
    selRuleBottom.setPosition(30, kSelY + kSelH, 180, 1);
    selRuleBottom.setColor(touchgfx::Color::getColorFromRGB(85, 85, 85));
    selRuleBottom.setVisible(false);
    add(selRuleBottom);
    selBar.setPosition(26, kSelY + 6, 3, kSelH - 12);
    selBar.setVisible(false);
    add(selBar);

    for (uint8_t i = 0; i < kSlots; ++i) {
        mRowIconId[i] = Bitmap::dynamicBitmapCreateExternal(NotifApps::kIconSmallWH,
                NotifApps::kIconSmallWH, mRowPixels[i], Bitmap::ABGR2222);
        rowIcon[i].setXY(kRows[i].iconX, kRows[i].y + 3);
        if (mRowIconId[i] != BITMAP_INVALID) {
            rowIcon[i].setBitmap(Bitmap(mRowIconId[i]));
        }
        rowIcon[i].setVisible(false);
        add(rowIcon[i]);
    }
    for (uint8_t i = 0; i < kSlots; ++i) {
        rowText[i].setPosition(kRows[i].textX, kRows[i].y + 3, kRows[i].textW, 24);
        rowText[i].setColor(i == kCenterSlot ?
                touchgfx::Color::getColorFromRGB(255, 255, 255) :
                touchgfx::Color::getColorFromRGB(170, 170, 170));
        rowText[i].setWideTextAction(WIDE_TEXT_WORDWRAP_ELLIPSIS);
        rowText[i].setWildcard(rowBuffer[i]);
        rowText[i].setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_SEMIBOLD_18_L));
        rowText[i].setVisible(false);
        add(rowText[i]);
    }
    rowSnippet.setPosition(kTextX, kSelY + 30, kTextW, 2 * kLineH + 2);
    rowSnippet.setLinespacing(kLineSpacing);
    rowSnippet.setColor(touchgfx::Color::getColorFromRGB(192, 192, 192));
    rowSnippet.setWideTextAction(WIDE_TEXT_WORDWRAP_ELLIPSIS);
    rowSnippet.setWildcard(rowSnippetBuffer);
    rowSnippet.setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_SEMIBOLD_18_L));
    rowSnippet.setVisible(false);
    add(rowSnippet);
}

void PhoneNotificationView::tearDownScreen()
{
    if (mIconId != BITMAP_INVALID) {
        Bitmap::dynamicBitmapDelete(mIconId);
        mIconId = BITMAP_INVALID;
    }
    for (auto &id : mRowIconId) {
        if (id != BITMAP_INVALID) {
            Bitmap::dynamicBitmapDelete(id);
            id = BITMAP_INVALID;
        }
    }
    PhoneNotificationViewBase::tearDownScreen();
}

void PhoneNotificationView::fillSourceApp()
{
    const NotifApps::Identity id = NotifApps::Resolve(mNotification->getAppId(),
            mNotification->getCategory());

    NotifApps::ComposeIcon(id, mIconPixels);
    appIcon.invalidate();
    accentRule.setColor(accentColor(id.accent));
    accentRule.invalidate();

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

bool PhoneNotificationView::isCallCategory(PhoneNotification::Category c)
{
    return c == PhoneNotification::Category::INCOMING_CALL ||
            c == PhoneNotification::Category::ACTIVE_CALL;
}

void PhoneNotificationView::setNotification(std::shared_ptr<PhoneNotification> notification)
{
    if (notification == nullptr) {
        return;
    }

    // Calls, and anything while a call is on screen, keep the original
    // single-notification behaviour and its priorities.
    const bool callOnScreen = mMode == Mode::Single && mNotification &&
            isCallCategory(mNotification->getCategory());
    if (isCallCategory(notification->getCategory()) || callOnScreen) {
        mOpenedFromList = false;
        if (mMode == Mode::List) {
            // A call takes over the list, with its own alert.
            hideList();
            title.setVisible(true);
            body.setVisible(true);
            mMode = Mode::Single;
            mNotification = nullptr;
        }
        showSingle(notification);
        return;
    }

    const bool arrived = rebuildBurst();
    if (mBurstCount >= 2) {
        if (arrived) {
            presenter->play(mBurst[mBurstCount - 1]->getCategory());
            restartLimits();
            mSelected = static_cast<int8_t>(mBurstCount - 1);   // newest
            mOpenedFromList = false;
            showList();
        } else if (mMode == Mode::List) {
            layoutList();
        }
        // In single mode opened from the list, a re-post just refreshes.
        return;
    }

    mOpenedFromList = false;
    showSingle(notification);
}

void PhoneNotificationView::refresh()
{
    if (mMode != Mode::List) {
        return;
    }
    rebuildBurst();
    if (mBurstCount >= 2) {
        if (mSelected >= mBurstCount) {
            mSelected = static_cast<int8_t>(mBurstCount - 1);
        }
        layoutList();
    } else if (mBurstCount == 1) {
        showSingle(mBurst[0]);      // mode is List: shown without a new alert
    } else {
        presenter->close();
    }
}

void PhoneNotificationView::showSingle(std::shared_ptr<PhoneNotification> notification)
{
    if (notification == nullptr) {
        return;
    }

    if (mMode == Mode::List) {
        hideList();
        title.setVisible(true);
        body.setVisible(true);
        mMode = Mode::Single;
        mNotification = notification;   // chosen from the list: no alert
    } else if (mNotification != notification) {
        if (mNotification) {
            if (!isHigherPriority(notification->getCategory(), mNotification->getCategory())) {
                return;
            }
        }

        presenter->play(notification->getCategory());
        mNotification = notification;
        restartLimits();    // a new arrival starts its own time
    }

    mNotification->markAsShown();
    mCounter = (mHidden && !isCallCategory(mNotification->getCategory())) ?
            skHiddenTimeout : readTimeout(*mNotification);

    setCategoryStyle(mNotification->getCategory());

    NotifApps::SanitizeUtf8(mNotification->getTitle().c_str(), mUtf8, sizeof(mUtf8));
    Unicode::fromUTF8(reinterpret_cast<const uint8_t *>(mUtf8), titleBuffer, TITLE_SIZE);
    titleBuffer[TITLE_SIZE - 1] = 0; // ensure string termination
    title.invalidate();

    fillSourceApp();


    switch (mNotification->getCategory()) {
        case PhoneNotification::Category::ACTIVE_CALL:
        case PhoneNotification::Category::INCOMING_CALL:
            fillCall();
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
            const size_t msgLen = NotifApps::SanitizeUtf8(mNotification->getMsg().c_str(),
                    &mUtf8[len], sizeof(mUtf8) - len);
            if (msgLen == 0) {
                // A photo, voice note or file with no caption: name it
                // instead of leaving the screen empty.
                std::snprintf(&mUtf8[len], sizeof(mUtf8) - len, "%s",
                        NotifApps::MediaPlaceholder(mNotification->getMsg().c_str()));
            }
            Unicode::fromUTF8(reinterpret_cast<const uint8_t *>(mUtf8), bodyFullBuffer, BODY_FULL_SIZE);
            break;
        }
    }

    bodyFullBuffer[BODY_FULL_SIZE - 1] = 0; // ensure string termination
    body.invalidate();

    if (isHiddenNow()) {
        fillHiddenSingle();
    }

    if (!isCallCategory(mNotification->getCategory())) {
        // The phone re-sending the same message keeps the place.
        const bool same = mScrollUid == mNotification->getUid() && !isHiddenNow();
        mScrollUid = isHiddenNow() ? 0 : mNotification->getUid();
        layoutBody(same);
    }
}

void PhoneNotificationView::layoutBody(bool keepScroll)
{
    bodyClip.invalidate();
    body.setWidth(kTextW);
    body.resizeHeightToCurrentText();
    if (body.getHeight() < kBodyH) {
        body.setHeight(kBodyH);
    }
    const int16_t extra = body.getHeight() - kBodyH;
    // Whole lines, so the window never stops half way through a line.
    mBodyMaxScroll = extra > 0 ? static_cast<int16_t>(((extra + kLineH - 1) / kLineH) * kLineH) : 0;
    if (!keepScroll) {
        mScrollY = 0;
    }
    if (mScrollY > mBodyMaxScroll) {
        mScrollY = mBodyMaxScroll;
    }
    body.setY(-mScrollY);
    bodyClip.invalidate();

    scrollTrack.invalidate();
    scrollThumb.invalidate();
    scrollTrack.setVisible(canScroll());
    scrollThumb.setVisible(canScroll());
    if (canScroll()) {
        const int32_t total = mBodyMaxScroll + kBodyH;
        int16_t h = static_cast<int16_t>((int32_t)kBodyH * kBodyH / total);
        if (h < kScrollThumbMinH) {
            h = kScrollThumbMinH;
        }
        const int16_t y = static_cast<int16_t>(kBodyY +
                (int32_t)(kBodyH - h) * mScrollY / mBodyMaxScroll);
        scrollThumb.setPosition(kScrollBarX, y, 2, h);
    }
    scrollTrack.invalidate();
    scrollThumb.invalidate();

    // The left buttons light up while there is more to read that way.
    buttons.setL1(mScrollY > 0 ? Buttons::WHITE : Buttons::NONE);
    buttons.setL2(mScrollY < mBodyMaxScroll ? Buttons::WHITE : Buttons::NONE);
}

bool PhoneNotificationView::scrollBody(int8_t dir)
{
    if (!canScroll()) {
        return false;
    }
    int16_t y = static_cast<int16_t>(mScrollY + dir * kScrollStep);
    if (y < 0) {
        y = 0;
    }
    if (y > mBodyMaxScroll) {
        y = mBodyMaxScroll;
    }
    if (y == mScrollY) {
        return false;
    }
    mScrollY = y;
    layoutBody(true);
    return true;
}

uint16_t PhoneNotificationView::readTimeout(const PhoneNotification &n) const
{
    // A fixed time when one is set in Settings > Notifications. Otherwise
    // 10 s for a short message, one more second per 15 characters past 60
    // (about reading speed on a small screen), at most 25 s.
    if (mScreenTimeS > 0) {
        return static_cast<uint16_t>(GUI_CONFIG_MS_2_TICKS(mScreenTimeS * 1000U));
    }
    const size_t chars = n.getTitle().size() + n.getSubTitle().size() + n.getMsg().size();
    uint32_t ms = 10 * 1000;
    if (chars > 60) {
        ms += static_cast<uint32_t>((chars - 60) / 15) * 1000;
    }
    if (ms > 25 * 1000) {
        ms = 25 * 1000;
    }
    return static_cast<uint16_t>(GUI_CONFIG_MS_2_TICKS(ms));
}

void PhoneNotificationView::setFacing(bool facing)
{
    if (mFacing && !facing && mCounter < skAfterLookTimeout) {
        mCounter = skAfterLookTimeout;  // a moment to look back
    }
    mFacing = facing;
}

void PhoneNotificationView::restartLimits()
{
    mFacingTicks = 0;
    mOpenTicks = 0;
}

bool PhoneNotificationView::overLimit()
{
    // Whatever keeps it open (a face up on a desk, the phone updating the
    // same message), a popup nobody touches closes after 25 s.
    if (mOpenTicks < skMaxOpen) {
        mOpenTicks++;
        return false;
    }
    return true;
}

void PhoneNotificationView::closeDone()
{
    // Closed by the user or by time: what came in before it is not shown
    // again one by one (it stays in the notifications list).
    presenter->markAllShown();
    presenter->close();
}

bool PhoneNotificationView::holdForReader()
{
    // Someone is reading: the clock stands still (overLimit() still applies).
    if (!mFacing || mFacingTicks >= skFacingMax) {
        return false;
    }
    mFacingTicks++;
    return true;
}

bool PhoneNotificationView::isPhoneApp(const NotifApps::Identity &id)
{
    return id.name == nullptr || std::strcmp(id.name, "Phone") == 0;
}

void PhoneNotificationView::fillCall()
{
    const NotifApps::Identity id = NotifApps::Resolve(mNotification->getAppId(),
            mNotification->getCategory());
    const bool incoming = mNotification->getCategory() == PhoneNotification::Category::INCOMING_CALL;

    // Caller: large Poppins when the name has no accents (Poppins is ASCII
    // only), else Montserrat, which has them.
    title.invalidate();
    const char *caller = mUtf8;
    NotifApps::SanitizeUtf8(mNotification->getTitle().c_str(), mUtf8, sizeof(mUtf8));
    if (mUtf8[0] == 0) {
        caller = "Unknown";
    }
    if (isAscii(caller)) {
        title.setPosition(30, kCallerY, 180, 34);
        title.setTypedText(touchgfx::TypedText(T_TMP_SEMIBOLD_25));
    } else {
        title.setPosition(30, kCallerY + 6, 180, 24);
        title.setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_SEMIBOLD_18));
    }
    Unicode::fromUTF8(reinterpret_cast<const uint8_t *>(caller), titleBuffer, TITLE_SIZE);
    titleBuffer[TITLE_SIZE - 1] = 0;
    title.invalidate();

    // What kind of call: the app for app calls ("WhatsApp call").
    if (!isPhoneApp(id)) {
        std::snprintf(mUtf8, sizeof(mUtf8), "%s call", id.name);
    } else {
        std::snprintf(mUtf8, sizeof(mUtf8), "%s", incoming ? "Incoming call" : "Call");
    }
    Unicode::fromUTF8(reinterpret_cast<const uint8_t *>(mUtf8), bodyFullBuffer, BODY_FULL_SIZE);
    body.invalidate();

    if (!incoming) {
        fillActiveCallTime();
    }
}

void PhoneNotificationView::setPrivacy(bool on)
{
    mHidden = on;
}

bool PhoneNotificationView::isHiddenNow() const
{
    if (!mHidden) {
        return false;
    }
    if (mMode == Mode::List) {
        return true;
    }
    return mNotification != nullptr && !isCallCategory(mNotification->getCategory());
}

const char *PhoneNotificationView::privateName(const NotifApps::Identity &id,
                                               PhoneNotification::Category c)
{
    if (id.name != nullptr) {
        return id.name;
    }
    switch (c) {
        case PhoneNotification::Category::EMAIL:       return "Email";
        case PhoneNotification::Category::MISSED_CALL: return "Missed call";
        case PhoneNotification::Category::MESSAGE:     return "Message";
        default:                                       return "Notification";
    }
}

void PhoneNotificationView::fillHiddenSingle()
{
    // Only the app: its name where the sender goes, the time on the app
    // line, and a hint instead of the message.
    const NotifApps::Identity id = NotifApps::Resolve(mNotification->getAppId(),
            mNotification->getCategory());

    Unicode::fromUTF8(reinterpret_cast<const uint8_t *>(privateName(id, mNotification->getCategory())),
            titleBuffer, TITLE_SIZE);
    titleBuffer[TITLE_SIZE - 1] = 0;
    title.invalidate();

    const std::tm ts = mNotification->getTimestamp();
    Unicode::snprintf(appLineBuffer, APPLINE_SIZE, "%02u:%02u",
            (unsigned)ts.tm_hour, (unsigned)ts.tm_min);
    appLine.invalidate();

    Unicode::fromUTF8(reinterpret_cast<const uint8_t *>(kPrivateHint), bodyFullBuffer, BODY_FULL_SIZE);
    bodyFullBuffer[BODY_FULL_SIZE - 1] = 0;
    body.setColor(touchgfx::Color::getColorFromRGB(128, 128, 128));
    body.invalidate();
}

void PhoneNotificationView::reveal()
{
    if (!mHidden) {
        return;
    }
    const bool wasHidden = isHiddenNow();
    mHidden = false;
    if (!wasHidden) {
        return;     // a call: nothing was hidden
    }

    if (mMode == Mode::List) {
        mCounter = skListTimeout;
        layoutList();
    } else {
        showSingle(mNotification);  // same notification: refills, no alert
    }
}

void PhoneNotificationView::removed(uint32_t uid, bool all)
{
    if (!all && (mMode == Mode::List || mOpenedFromList)) {
        const bool onScreen = mNotification != nullptr && mNotification->getUid() == uid;
        rebuildBurst();
        if (mMode == Mode::List && mBurstCount >= 2) {
            if (mSelected >= mBurstCount) {
                mSelected = static_cast<int8_t>(mBurstCount - 1);
            }
            layoutList();
            return;
        }
        if (mMode == Mode::List && mBurstCount == 0) {
            presenter->close();
            return;
        }
        if (mMode == Mode::Single && !onScreen) {
            return;     // something else in the burst went away
        }
        if (mBurstCount == 1) {
            // One left: show it full screen, without alerting again.
            mOpenedFromList = false;
            mMode = Mode::List;
            showSingle(mBurst[0]);
            return;
        }
    }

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
    if (mMode == Mode::List) {
        if (mCounter > 0 && !holdForReader()) {
            mCounter--;
        }
        if (mCounter == 0 || overLimit()) {
            closeDone();
        }
        return;
    }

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
            presenter->play(mNotification->getCategory());
        }
    } else {
        if (mCounter > 0 && !holdForReader()) {
            mCounter--;
        }
        if (overLimit()) {
            closeDone();
        } else if (mCounter == 0) {
            if (mOpenedFromList) {
                showList();     // back to the list it was opened from
            } else {
                closeDone();
            }
        }
    }
}

void PhoneNotificationView::handleKeyEvent(uint8_t key)
{
    if (isHiddenNow()) {
        // First press only reveals; R2 dismisses without showing anything.
        if (key == Gui::Config::Button::R2) {
            closeDone();
        } else {
            reveal();
        }
        return;
    }

    if (mMode == Mode::List) {
        mCounter = skListTimeout;
        restartLimits();
        if (key == Gui::Config::Button::L1 && mSelected > 0) {
            mSelected--;
            layoutList();
        } else if (key == Gui::Config::Button::L2 && mSelected + 1 < mBurstCount) {
            mSelected++;
            layoutList();
        } else if (key == Gui::Config::Button::R1) {
            openSelected();
        } else if (key == Gui::Config::Button::R2) {
            closeDone();
        }
        return;
    }

    if (mNotification == nullptr) {
        presenter->close();
        return;
    }

    // Any press means someone is reading: start the time again.
    mCounter = readTimeout(*mNotification);
    restartLimits();

    if (!isCallCategory(mNotification->getCategory()) &&
            (key == Gui::Config::Button::L1 || key == Gui::Config::Button::L2)) {
        // Scroll a long message; each press gives another full 25 s.
        scrollBody(key == Gui::Config::Button::L1 ? -1 : 1);
        if (mCounter < skMaxOpen) {
            mCounter = skMaxOpen;
        }
        return;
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
            // Back to the watch; the call goes on.
            presenter->dismissCall(mNotification);
            presenter->close();
        } else if (mNotification->getCategory() == PhoneNotification::Category::INCOMING_CALL) {
            // Silence the watch and go back to it; the phone keeps ringing.
            mNotification->markAsRead();
            presenter->stopPlay();
            presenter->dismissCall(mNotification);
            presenter->close();
        } else if (mOpenedFromList) {
            // Back to the list it was opened from
            showList();
        } else {
            // Hide message
            closeDone();
        }
    }
}

void PhoneNotificationView::setCategoryStyle(PhoneNotification::Category category)
{
    buttons.setL1(Buttons::NONE);
    buttons.setL2(Buttons::NONE);
    buttons.setR1(Buttons::NONE);
    buttons.setR2(Buttons::NONE);

    // Old areas first, before anything moves.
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
    background.invalidate();
    appIcon.invalidate();
    appLine.invalidate();
    accentRule.invalidate();
    title.invalidate();
    body.invalidate();
    bodyClip.invalidate();
    scrollTrack.invalidate();
    scrollThumb.invalidate();
    scrollTrack.setVisible(false);
    scrollThumb.setVisible(false);
    mBodyMaxScroll = 0;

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

    // Every kind is full screen now; the teal strip is no longer used.
    background.setVisible(false);
    appIcon.setVisible(false);
    appLine.setVisible(false);
    accentRule.setVisible(false);

    const NotifApps::Identity id = NotifApps::Resolve(mNotification->getAppId(), category);

    switch (category) {
        case PhoneNotification::Category::ACTIVE_CALL:
        case PhoneNotification::Category::INCOMING_CALL: {
            const bool incoming = category == PhoneNotification::Category::INCOMING_CALL;
            if (incoming) {
                buttons.setR1(Buttons::AMBER);
                labelAnswer.setVisible(true);
                buttons.setL2(Buttons::RED);
                labelDecline.setVisible(true);
            } else {
                buttons.setR1(Buttons::RED);
                labelEndCall.setVisible(true);
            }
            // R2 leaves the screen while the call goes on (and silences
            // the watch for an incoming one).
            buttons.setR2(Buttons::WHITE);
            Unicode::snprintf(labelMuteBuffer, LABELMUTE_SIZE, "%s", incoming ? "Silence" : "Back");
            labelMute.setVisible(true);

            // The official call picture for the phone's own calls, the app's
            // icon for app calls (WhatsApp, FaceTime...).
            if (isPhoneApp(id) || mIconId == BITMAP_INVALID) {
                touchgfx::Image &img = incoming ? imageCallIncoming : imageCallActive;
                img.setXY(kCallImageX, kCallImageY);
                img.setVisible(true);
            } else {
                appIcon.setXY(kIconX, kCallIconY);
                appIcon.setVisible(true);
            }

            title.setColor(touchgfx::Color::getColorFromRGB(255, 255, 255));
            title.setLinespacing(0);
            bodyClip.setPosition(0, 0, HAL::DISPLAY_WIDTH, HAL::DISPLAY_HEIGHT);
            body.setPosition(30, kCallStatusY, 180, 24);
            body.setWideTextAction(WIDE_TEXT_WORDWRAP_ELLIPSIS);
            body.setLinespacing(0);
            body.setColor(touchgfx::Color::getColorFromRGB(128, 128, 128));
            body.setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_ITALIC_18));

            time.setPosition(60, kCallTimerY, 120, 32);
            time.setColor(touchgfx::Color::getColorFromRGB(192, 192, 192));
            time.setTypedText(touchgfx::TypedText(T_TMP_SEMIBOLD_25));
            time.setVisible(!incoming);
            break;
        }
        case PhoneNotification::Category::MISSED_CALL:
        case PhoneNotification::Category::EMAIL:
        case PhoneNotification::Category::MESSAGE:
        case PhoneNotification::Category::UNSPECIFIED:
        default:
            buttons.setR1(Buttons::AMBER);
            buttons.setR2(Buttons::WHITE);

            // Icon on top, sender, app and time, then the message.
            appLine.setVisible(true);
            accentRule.setVisible(true);
            if (mIconId != BITMAP_INVALID) {
                appIcon.setXY(kIconX, kIconY);
                appIcon.setVisible(true);
            } else {
                // No free dynamic bitmap slot: fall back to the category icon.
                imageMessage.setVisible(category != PhoneNotification::Category::EMAIL &&
                        category != PhoneNotification::Category::MISSED_CALL);
                imageEmail.setVisible(category == PhoneNotification::Category::EMAIL);
                imageCallMissed.setVisible(category == PhoneNotification::Category::MISSED_CALL);
                imageMessage.setXY(kCallImageX, 0);
                imageEmail.setXY(kCallImageX, 0);
                imageCallMissed.setXY(kCallImageX, 0);
            }

            title.setPosition(kTextX, kTitleY, kTextW, 24);
            title.setLinespacing(0);
            title.setColor(touchgfx::Color::getColorFromRGB(255, 255, 255));
            title.setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_SEMIBOLD_18));
            // The window shows four lines; the text inside is as tall as it
            // needs (layoutBody) and moves up as it is scrolled.
            bodyClip.setPosition(kTextX, kBodyY, kTextW, kBodyH);
            body.setPosition(0, -mScrollY, kTextW, kBodyH);
            body.setWideTextAction(WIDE_TEXT_WORDWRAP);
            body.setLinespacing(kLineSpacing);
            body.setColor(touchgfx::Color::getColorFromRGB(192, 192, 192));
            body.setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_SEMIBOLD_18_L));
            break;
    }

    background.invalidate();
    appIcon.invalidate();
    appLine.invalidate();
    accentRule.invalidate();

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
    bodyClip.invalidate();
}

void PhoneNotificationView::fillActiveCallTime()
{
    // Counted from when the watch saw the call answered: the phone does not
    // send the call's duration.
    uint32_t timePass = presenter->callElapsedMs(*mNotification) / 1000;
    uint16_t h = 0;
    uint8_t m = 0;
    uint8_t s = 0;
    Gui::Utils::sec2hms(timePass, h, m, s);

    if (h > 0) {
        Unicode::snprintf(callTimeBuffer, CALLTIME_SIZE, "%u:%02u:%02u", h, m, s);
    } else {
        Unicode::snprintf(callTimeBuffer, CALLTIME_SIZE, "%u:%02u", m, s);
    }
    callTimeBuffer[CALLTIME_SIZE - 1] = 0; // ensure string termination
    time.invalidate();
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

// ---------------------------------------------------------------------------
// List mode
// ---------------------------------------------------------------------------

bool PhoneNotificationView::rebuildBurst()
{
    std::shared_ptr<PhoneNotification> prev[NotifApps::kBurstMax];
    const uint8_t prevCount = mBurstCount;
    for (uint8_t i = 0; i < prevCount; ++i) {
        prev[i] = mBurst[i];
    }

    for (auto &p : mBurst) {
        p.reset();
    }
    mBurstCount = static_cast<uint8_t>(presenter->getBurst(mBurst));

    bool arrived = false;
    for (uint8_t i = 0; i < mBurstCount; ++i) {
        bool known = false;
        for (uint8_t k = 0; k < prevCount; ++k) {
            known = known || (prev[k] && *prev[k] == *mBurst[i]);
        }
        // The one already on screen in single mode is not a new arrival.
        known = known || (mNotification && *mNotification == *mBurst[i]);
        arrived = arrived || !known;
    }
    return arrived;
}

void PhoneNotificationView::hideList()
{
    listHeader.setVisible(false);
    selBar.setVisible(false);
    selRuleTop.setVisible(false);
    selRuleBottom.setVisible(false);
    rowSnippet.setVisible(false);
    for (uint8_t i = 0; i < kSlots; ++i) {
        rowIcon[i].setVisible(false);
        rowText[i].setVisible(false);
    }
    invalidate();
}

void PhoneNotificationView::showList()
{
    rebuildBurst();
    if (mBurstCount < 2) {
        // The burst shrank while a notification was open: nothing to go
        // back to.
        presenter->close();
        return;
    }
    if (mSelected >= mBurstCount) {
        mSelected = static_cast<int8_t>(mBurstCount - 1);
    }

    mMode = Mode::List;
    mOpenedFromList = false;
    mCounter = mHidden ? skHiddenTimeout : skListTimeout;

    // Hide the single-notification widgets.
    background.setVisible(false);
    title.setVisible(false);
    body.setVisible(false);
    scrollTrack.invalidate();
    scrollThumb.invalidate();
    scrollTrack.setVisible(false);
    scrollThumb.setVisible(false);
    appLine.setVisible(false);
    accentRule.setVisible(false);
    appIcon.setVisible(false);
    time.setVisible(false);
    imageCallActive.setVisible(false);
    imageCallIncoming.setVisible(false);
    imageCallMissed.setVisible(false);
    imageEmail.setVisible(false);
    imageMessage.setVisible(false);
    labelMute.setVisible(false);
    labelDecline.setVisible(false);
    labelEndCall.setVisible(false);
    labelAnswer.setVisible(false);

    buttons.setL1(Buttons::WHITE);
    buttons.setL2(Buttons::WHITE);
    buttons.setR1(Buttons::AMBER);
    buttons.setR2(Buttons::WHITE);

    for (uint8_t i = 0; i < mBurstCount; ++i) {
        mBurst[i]->markAsShown();
    }

    layoutList();
    invalidate();
}

void PhoneNotificationView::layoutList()
{
    // "3 notifications", or "2 / 3" style position when scrolling would help.
    std::snprintf(mUtf8, sizeof(mUtf8), "%u notifications", (unsigned)mBurstCount);
    Unicode::fromUTF8(reinterpret_cast<const uint8_t *>(mUtf8), listHeaderBuffer,
            sizeof(listHeaderBuffer) / sizeof(listHeaderBuffer[0]));
    listHeader.setVisible(true);
    listHeader.invalidate();

    buttons.setL1(mSelected > 0 ? Buttons::WHITE : Buttons::NONE);
    buttons.setL2(mSelected + 1 < mBurstCount ? Buttons::WHITE : Buttons::NONE);

    for (uint8_t slot = 0; slot < kSlots; ++slot) {
        const int idx = mSelected + static_cast<int>(slot) - kCenterSlot;
        const bool used = idx >= 0 && idx < mBurstCount;
        rowText[slot].invalidate();

        rowIcon[slot].invalidate();
        if (!used) {
            rowText[slot].setVisible(false);
            rowIcon[slot].setVisible(false);
            continue;
        }

        const auto &n = mBurst[idx];
        const NotifApps::Identity id = NotifApps::Resolve(n->getAppId(), n->getCategory());

        // Row text: the sender; the app name when there is none, or when
        // the content is private.
        const bool hidden = isHiddenNow();
        const char *who = hidden ? privateName(id, n->getCategory())
                : n->getTitle().empty() ? (id.name ? id.name : "") : n->getTitle().c_str();
        NotifApps::SanitizeUtf8(who, mUtf8, sizeof(mUtf8));
        Unicode::fromUTF8(reinterpret_cast<const uint8_t *>(mUtf8), rowBuffer[slot], ROW_SIZE);
        rowBuffer[slot][ROW_SIZE - 1] = 0;
        rowText[slot].setVisible(true);
        rowText[slot].invalidate();

        NotifApps::ComposeIcon(id, mRowPixels[slot], NotifApps::kIconSmallWH);
        rowIcon[slot].setVisible(mRowIconId[slot] != BITMAP_INVALID);
        rowIcon[slot].invalidate();

        if (slot == kCenterSlot) {
            selBar.setColor(accentColor(id.accent));
            selBar.setVisible(true);
            selBar.invalidate();
            selRuleTop.setVisible(true);
            selRuleBottom.setVisible(true);

            // Snippet: the message, or the subtitle when there is no message;
            // the hint while private.
            const std::string &src = n->getMsg().empty() ? n->getSubTitle() : n->getMsg();
            NotifApps::SanitizeUtf8(hidden ? kPrivateHint : src.c_str(), mUtf8, sizeof(mUtf8));
            rowSnippet.setColor(hidden ? touchgfx::Color::getColorFromRGB(128, 128, 128)
                                       : touchgfx::Color::getColorFromRGB(192, 192, 192));
            for (char *c = mUtf8; *c; ++c) {
                if (*c == '\n') {
                    *c = ' ';   // one line
                }
            }
            Unicode::fromUTF8(reinterpret_cast<const uint8_t *>(mUtf8), rowSnippetBuffer, SNIPPET_SIZE);
            rowSnippetBuffer[SNIPPET_SIZE - 1] = 0;
            rowSnippet.setVisible(true);
            rowSnippet.invalidate();
        }
    }
}

void PhoneNotificationView::openSelected()
{
    if (mSelected < 0 || mSelected >= mBurstCount) {
        return;
    }
    std::shared_ptr<PhoneNotification> n = mBurst[mSelected];

    hideList();
    title.setVisible(true);
    body.setVisible(true);
    mMode = Mode::List;         // showSingle() switches it and skips the alert
    showSingle(n);
    mOpenedFromList = true;
}
