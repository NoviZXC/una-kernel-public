#include <gui/phonenotification_screen/PhoneNotificationView.hpp>
#include <touchgfx/Color.hpp>
#include <touchgfx/canvas_widget_renderer/CanvasWidgetRenderer.hpp>
#include <cstdio>
#include <cstring>

namespace {
// Full-screen message on the 240x240 round display. The text column
// (x 35..205) stays clear of the button hints on both edges.
//
// Two layouts, chosen in Settings > Notifications > Layout:
//  - Classic (default): the app's icon on top, the sender centred, the app
//    and the time under it, a short rule in the app's colour, four lines.
//  - More text: the menus' Title with the app, the icon and the sender on
//    one line, six lines.
constexpr int16_t kTextX = 35;
constexpr int16_t kTextW = 170;
constexpr int16_t kLineSpacing = -2;
constexpr int16_t kLineH = 24 + kLineSpacing;  // Montserrat 18: 24 px font height
constexpr int16_t kIconX = 102;
constexpr int16_t kSideBarY = 81;   // SideBarSmall, as on the details screen

// Classic
constexpr int16_t kClassicIconY = 8;
constexpr int16_t kClassicTitleY = 46;
constexpr int16_t kAppLineY = 70;
// A little wider than the text column, for "WhatsApp · 12:05p": at this
// height the button hints leave x 30..210 free.
constexpr int16_t kAppLineX = 30;
constexpr int16_t kAppLineW = 180;
constexpr int16_t kRuleY = 97;      // short accent-coloured rule under the app line
constexpr int16_t kClassicBodyY = 102;
constexpr int16_t kClassicBodyLines = 4;

// More text
constexpr int16_t kHeadX = 50;      // Title, where every menu has it
constexpr int16_t kSenderY = 42;
constexpr int16_t kSenderTextX = kTextX + 30;
constexpr int16_t kDenseBodyY = 66;
constexpr int16_t kDenseBodyLines = 6;
// Its private view: the icon in the middle and the hint under it.
constexpr int16_t kHiddenIconY = 56;
constexpr int16_t kHiddenHintY = 104;

// Calls: the call picture (or the app's icon for app calls) on top, the
// caller large, then what kind of call and, once answered, how long.
constexpr int16_t kCallImageX = 95;     // 50 px official call images
constexpr int16_t kCallImageY = 10;
constexpr int16_t kCallIconY = 16;      // 36 px app icon, same centre
constexpr int16_t kCallerY = 80;
constexpr int16_t kCallStatusY = 116;
constexpr int16_t kCallTimerY = 138;

// List layout: the selected notification in the middle (sender, then two
// lines of its text), the others around it, inset to follow the circle.
struct RowGeom { int16_t y; int16_t iconX; int16_t textX; int16_t textW; };
struct ListGeom {
    uint8_t slots;      // rows on screen
    uint8_t center;     // which of them is the selected one
    int16_t selY;
    int16_t selH;
    int16_t iconDy;     // icon and text inside a row
    int16_t textDy;
    int16_t snippetY;
    uint8_t dim;        // grey of the rows that are not selected
    RowGeom rows[5];
};
// Classic: a header, two rows above the selection and two below; the
// selection between two thin rules, with a bar in the app's colour.
constexpr int16_t kHeaderY = 10;
constexpr ListGeom kClassicList = {
    5, 2, 98, 78, 3, 3, 98 + 30, 170,
    {
        {98 - 2 * 30 - 2,   40, 70, 130},
        {98 - 30 - 1,       30, 60, 150},
        {98 + 4,            kTextX, kTextX + 30, kTextW - 30},
        {98 + 78 + 2,       34, 64, 146},
        {98 + 78 + 30 + 2,  60, 90, 92},
    }
};
// More text: the menus' title and teal bar; one row above, two below.
constexpr ListGeom kDenseList = {
    4, 1, 84, 72, 1, 0, 84 + 2 + 24, 192,
    {
        {84 - 24 - 8,           kTextX, kSenderTextX, kTextW - 30},
        {84 + 2,                kTextX, kSenderTextX, kTextW - 30},
        {84 + 72 + 4,           kTextX, kSenderTextX, kTextW - 30},
        {84 + 72 + 4 + 24 + 2,  48, 78, 114},
        {0, 0, 0, 0},
    }
};

// Shown under the app name while the content is private. Montserrat 18 has
// the glyphs; there is no TouchGFX text for it yet.
constexpr const char *kPrivateHint = "Turn your wrist or press to read";

// "Instagram" as the sender of an Instagram notification says nothing new.
bool sameName(const char *a, const char *b)
{
    for (; *a != 0 && *b != 0; ++a, ++b) {
        const char x = (*a >= 'A' && *a <= 'Z') ? static_cast<char>(*a - 'A' + 'a') : *a;
        const char y = (*b >= 'A' && *b <= 'Z') ? static_cast<char>(*b - 'A' + 'a') : *b;
        if (x != y) {
            return false;
        }
    }
    return *a == 0 && *b == 0;
}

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

touchgfx::colortype grey(uint8_t v)
{
    return touchgfx::Color::getColorFromRGB(v, v, v);
}

// The time of day as the watch is set to show it: "16:05", or "4:05 PM"
// ("4:05p" where there is little room, as the sleep windows are written).
void formatClock(char *out, size_t size, const std::tm &ts, bool twelveHour, bool compact)
{
    const unsigned hour = static_cast<unsigned>(ts.tm_hour) % 24U;
    const unsigned min = static_cast<unsigned>(ts.tm_min) % 60U;
    if (!twelveHour) {
        std::snprintf(out, size, "%02u:%02u", hour, min);
        return;
    }
    const unsigned h12 = (hour % 12U == 0) ? 12U : hour % 12U;
    const bool pm = hour >= 12U;
    if (compact) {
        std::snprintf(out, size, "%u:%02u%c", h12, min, pm ? 'p' : 'a');
    } else {
        std::snprintf(out, size, "%u:%02u %s", h12, min, pm ? "PM" : "AM");
    }
}

const ListGeom &listGeom(bool dense)
{
    return dense ? kDenseList : kClassicList;
}

} // namespace

PhoneNotificationView::PhoneNotificationView()
{
    touchgfx::CanvasWidgetRenderer::setupBuffer(canvasBuffer, CANVAS_BUFFER_SIZE);
}

PhoneNotificationView::~PhoneNotificationView()
{
    touchgfx::CanvasWidgetRenderer::resetBuffer();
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

    // The selection bar goes under everything else of the list.
    selBar.setVisible(false);
    add(selBar);
    selRuleTop.setColor(grey(85));
    selRuleTop.setVisible(false);
    add(selRuleTop);
    selRuleBottom.setColor(grey(85));
    selRuleBottom.setVisible(false);
    add(selRuleBottom);

    headTitle.initialize();
    headTitle.setXY(kHeadX, 0);
    headTitle.setVisible(false);
    add(headTitle);

    mIconId = Bitmap::dynamicBitmapCreateExternal(NotifApps::kIconWH,
            NotifApps::kIconWH, mIconPixels, Bitmap::ABGR2222);
    appIcon.setXY(kIconX, kClassicIconY);
    if (mIconId != BITMAP_INVALID) {
        appIcon.setBitmap(Bitmap(mIconId));
    }
    appIcon.setVisible(false);
    add(appIcon);

    appLine.setPosition(kAppLineX, kAppLineY, kAppLineW, 24);
    appLine.setColor(grey(128));
    appLine.setLinespacing(0);
    appLine.setWideTextAction(WIDE_TEXT_WORDWRAP_ELLIPSIS);
    appLine.setWildcard(appLineBuffer);
    appLine.setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_ITALIC_18));
    appLine.setVisible(false);
    add(appLine);

    accentRule.setPosition(108, kRuleY, 24, 2);
    accentRule.setVisible(false);
    add(accentRule);

    listHeader.setPosition(40, kHeaderY, 160, 24);
    listHeader.setColor(grey(170));
    listHeader.setWideTextAction(WIDE_TEXT_WORDWRAP_ELLIPSIS);
    listHeader.setWildcard(listHeaderBuffer);
    listHeader.setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_SEMIBOLD_18));
    listHeader.setVisible(false);
    add(listHeader);

    for (uint8_t i = 0; i < kMaxSlots; ++i) {
        mRowIconId[i] = Bitmap::dynamicBitmapCreateExternal(NotifApps::kIconSmallWH,
                NotifApps::kIconSmallWH, mRowPixels[i], Bitmap::ABGR2222);
        if (mRowIconId[i] != BITMAP_INVALID) {
            rowIcon[i].setBitmap(Bitmap(mRowIconId[i]));
        }
        rowIcon[i].setVisible(false);
        add(rowIcon[i]);
    }
    for (uint8_t i = 0; i < kMaxSlots; ++i) {
        rowText[i].setWideTextAction(WIDE_TEXT_WORDWRAP_ELLIPSIS);
        rowText[i].setWildcard(rowBuffer[i]);
        rowText[i].setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_SEMIBOLD_18_L));
        rowText[i].setVisible(false);
        add(rowText[i]);
    }
    rowSnippet.setLinespacing(kLineSpacing);
    rowSnippet.setColor(grey(192));
    rowSnippet.setWideTextAction(WIDE_TEXT_WORDWRAP_ELLIPSIS);
    rowSnippet.setWildcard(rowSnippetBuffer);
    rowSnippet.setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_SEMIBOLD_18_L));
    rowSnippet.setVisible(false);
    add(rowSnippet);

    // The sender's icon of the "more text" layout shares the last row's
    // bitmap: that layout has one row less, and the two are never on screen
    // together. It keeps the screen at six dynamic bitmaps.
    senderIcon.setXY(kTextX, kSenderY + 1);
    if (senderIconId() != BITMAP_INVALID) {
        senderIcon.setBitmap(Bitmap(senderIconId()));
    }
    senderIcon.setVisible(false);
    add(senderIcon);

    // On top: it overlaps the left end of the teal bar.
    sideBar.initialize();
    sideBar.setXY(0, kSideBarY);
    sideBar.setVisible(false);
    add(sideBar);

    applyLayout();
}

void PhoneNotificationView::setMoreText(bool on)
{
    if (mDense == on) {
        return;
    }
    mDense = on;
    applyLayout();
}

void PhoneNotificationView::applyLayout()
{
    const ListGeom &g = listGeom(mDense);
    for (uint8_t i = 0; i < kMaxSlots; ++i) {
        const RowGeom &r = g.rows[i < g.slots ? i : g.slots - 1];
        rowIcon[i].setXY(r.iconX, r.y + g.iconDy);
        rowText[i].setPosition(r.textX, r.y + g.textDy, r.textW, 24);
        rowText[i].setColor(i == g.center ? grey(255) : grey(g.dim));
    }
    rowSnippet.setPosition(kTextX, g.snippetY, kTextW, 2 * kLineH + 2);
    if (mDense) {
        // The menus' teal bar under the whole selection.
        selBar.setPosition(16, g.selY, 208, g.selH);
        selBar.setColor(touchgfx::Color::getColorFromRGB(0, 85, 85));
    } else {
        // A bar in the app's colour left of it, between two rules.
        selBar.setPosition(26, g.selY + 6, 3, g.selH - 12);
        selRuleTop.setPosition(30, g.selY - 1, 180, 1);
        selRuleBottom.setPosition(30, g.selY + g.selH, 180, 1);
    }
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

void PhoneNotificationView::setHead(const char *ascii)
{
    uint16_t i = 0;
    for (; ascii != nullptr && ascii[i] != 0 && i < HEAD_SIZE - 1; ++i) {
        const char c = ascii[i];
        headBuffer[i] = static_cast<Unicode::UnicodeChar>(
                (c >= 'a' && c <= 'z') ? c - 'a' + 'A' : c);
    }
    headBuffer[i] = 0;
    headTitle.set(headBuffer);
    headTitle.invalidate();
}

void PhoneNotificationView::fillSourceApp()
{
    const NotifApps::Identity id = NotifApps::Resolve(mNotification->getAppId(),
            mNotification->getCategory());

    NotifApps::ComposeIcon(id, mIconPixels);
    appIcon.invalidate();

    if (mDense) {
        NotifApps::ComposeIcon(id, senderPixels(), NotifApps::kIconSmallWH);
        senderIcon.invalidate();
        // The app where the menus have their title; what kind of
        // notification it is when the app is not one the watch knows.
        setHead(privateName(id, mNotification->getCategory()));
    } else {
        accentRule.setColor(accentColor(id.accent));
        accentRule.invalidate();
    }
}

void PhoneNotificationView::fillAppLine(const char *app)
{
    // "WhatsApp · 14:07", or "WhatsApp · 2:07p" on a 12-hour watch (the
    // short form: the long one rarely fits next to a name). Alone, the
    // time is written in full: "2:07 PM".
    char clock[12];
    formatClock(clock, sizeof(clock), mNotification->getTimestamp(), m12Hour, app != nullptr);
    const touchgfx::Font *font = touchgfx::TypedText(T_TMP_MONTSERRAT_ITALIC_18).getFont();

    // The time is what must stay whole: a name too long for the line
    // ("WA Business" at 12:30p) loses its end.
    char name[24] = "";
    if (app != nullptr) {
        std::snprintf(name, sizeof(name), "%s", app);
    }
    size_t len = std::strlen(name);
    for (;;) {
        char line[APPLINE_SIZE];
        if (name[0] != 0) {
            std::snprintf(line, sizeof(line), "%s%s \xC2\xB7 %s", name,
                    (app != nullptr && len < std::strlen(app)) ? "." : "", clock);
        } else {
            std::snprintf(line, sizeof(line), "%s", clock);
        }
        Unicode::fromUTF8(reinterpret_cast<const uint8_t *>(line), appLineBuffer, APPLINE_SIZE);
        appLineBuffer[APPLINE_SIZE - 1] = 0;
        if (font == nullptr || len <= 3 || font->getStringWidth(appLineBuffer) <= kAppLineW - 2) {
            break;
        }
        // One character less (a whole one: names can have accents).
        do {
            --len;
        } while (len > 3 && (static_cast<uint8_t>(name[len]) & 0xC0) == 0x80);
        while (len > 3 && name[len - 1] == ' ') {
            --len;
        }
        name[len] = 0;
    }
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

    const size_t senderLen = NotifApps::SanitizeUtf8(mNotification->getTitle().c_str(),
            mUtf8, sizeof(mUtf8));
    Unicode::fromUTF8(reinterpret_cast<const uint8_t *>(mUtf8), titleBuffer, TITLE_SIZE);
    titleBuffer[TITLE_SIZE - 1] = 0; // ensure string termination
    title.invalidate();

    fillSourceApp();

    if (!isCallCategory(mNotification->getCategory())) {
        // No sender, one in a script the font lacks, or just the app's
        // name again: nothing to say twice.
        const NotifApps::Identity id = NotifApps::Resolve(mNotification->getAppId(),
                mNotification->getCategory());
        const char *app = privateName(id, mNotification->getCategory());
        const bool noSender = senderLen == 0 || sameName(mUtf8, app);
        if (mDense) {
            // The title already has the app: the time it arrived takes the
            // sender's place next to the icon.
            if (noSender) {
                char clock[12];
                formatClock(clock, sizeof(clock), mNotification->getTimestamp(), m12Hour, false);
                Unicode::fromUTF8(reinterpret_cast<const uint8_t *>(clock), titleBuffer, TITLE_SIZE);
            }
            const bool icon = senderIconId() != BITMAP_INVALID;
            senderIcon.setVisible(icon);
            title.setX(icon ? kSenderTextX : kTextX);
            title.setWidth(kTextX + kTextW - title.getX());
            senderIcon.invalidate();
        } else if (noSender) {
            // The app takes the sender's place; only the time under it.
            Unicode::fromUTF8(reinterpret_cast<const uint8_t *>(app), titleBuffer, TITLE_SIZE);
            titleBuffer[TITLE_SIZE - 1] = 0;
            fillAppLine(nullptr);
        } else {
            fillAppLine(id.name);
        }
        title.invalidate();
    }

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
                // A photo, voice note or file with no caption, or text in a
                // script the font lacks: say so instead of an empty screen.
                std::snprintf(&mUtf8[len], sizeof(mUtf8) - len, "%s",
                        NotifApps::MediaPlaceholder(mNotification->getMsg().c_str()));
            }
            Unicode::fromUTF8(reinterpret_cast<const uint8_t *>(mUtf8), bodyFullBuffer, BODY_FULL_SIZE);
            bodyFullBuffer[BODY_FULL_SIZE - 1] = 0;
            wrapLongWords();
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

void PhoneNotificationView::wrapLongWords()
{
    // Word wrap only breaks at spaces: a link or a long number wider than
    // the column would be cut at the edge and its end never seen. Break
    // such a word where the column ends.
    const touchgfx::Font *font = touchgfx::TypedText(T_TMP_MONTSERRAT_SEMIBOLD_18_L).getFont();
    if (font == nullptr) {
        return;
    }
    const int32_t maxW = kTextW - 6;    // kerning is not counted: leave room
    uint16_t len = Unicode::strlen(bodyFullBuffer);
    int32_t w = 0;
    for (uint16_t i = 0; i < len; ++i) {
        const Unicode::UnicodeChar c = bodyFullBuffer[i];
        if (c == ' ' || c == '\n') {
            w = 0;
            continue;
        }
        const int32_t cw = font->getCharWidth(c);
        if (w + cw > maxW) {
            if (len + 2 > BODY_FULL_SIZE) {
                break;
            }
            std::memmove(&bodyFullBuffer[i + 1], &bodyFullBuffer[i],
                    (len - i + 1) * sizeof(bodyFullBuffer[0]));
            bodyFullBuffer[i] = '\n';
            ++len;
            w = 0;      // the next round counts the character that moved
            continue;
        }
        w += cw;
    }
}

void PhoneNotificationView::layoutBody(bool keepScroll)
{
    bodyClip.invalidate();
    body.setWidth(kTextW);
    body.resizeHeightToCurrentText();
    const int16_t textH = body.getHeight();
    // The private hint of the "more text" layout has its own place and
    // style (fillHiddenSingle).
    const bool placed = isHiddenNow() && mDense;
    // A short text sits in the middle of the window, not in its top-left
    // corner: one or two lines centred, more lines left-aligned as a text
    // reads best. One that fills the window starts at the top, as before.
    int16_t top = 0;
    if (!placed) {
        const bool few = textH <= 2 * kLineH + 2;
        body.setTypedText(touchgfx::TypedText(few ? T_TMP_MONTSERRAT_SEMIBOLD_18
                                                  : T_TMP_MONTSERRAT_SEMIBOLD_18_L));
        if (textH < mBodyH) {
            top = static_cast<int16_t>((mBodyH - textH) / 2);
        }
    }
    if (textH < mBodyH) {
        body.setHeight(mBodyH - top);
    }
    const int16_t extra = body.getHeight() + top - mBodyH;
    // Whole lines, so the window never stops half way through a line.
    mBodyMaxScroll = extra > 0 ? static_cast<int16_t>(((extra + kLineH - 1) / kLineH) * kLineH) : 0;
    if (!keepScroll) {
        mScrollY = 0;
    }
    if (mScrollY > mBodyMaxScroll) {
        mScrollY = mBodyMaxScroll;
    }
    body.setY(top - mScrollY);
    bodyClip.invalidate();

    // The menus' side bar: one step per page.
    sideBar.invalidate();
    sideBar.setVisible(canScroll());
    if (canScroll()) {
        const int16_t step = mBodyH - 2 - kLineH;
        const uint16_t pages = static_cast<uint16_t>((mBodyMaxScroll + step - 1) / step + 1);
        uint16_t page = static_cast<uint16_t>((mScrollY + step - 1) / step);
        if (page >= pages) {
            page = pages - 1;
        }
        sideBar.setCount(pages);
        sideBar.setActiveId(page);
    }
    sideBar.invalidate();

    // As in the menus, the side bar stands alone on the left: with the L1
    // and L2 arcs lit above and below it, its handle read as a third button.
    buttons.setL1(Buttons::NONE);
    buttons.setL2(Buttons::NONE);
}

bool PhoneNotificationView::scrollBody(int8_t dir)
{
    if (!canScroll()) {
        return false;
    }
    // A page less one line: the last line read stays on screen.
    int16_t y = static_cast<int16_t>(mScrollY + dir * (mBodyH - 2 - kLineH));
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
    if (!mDense) {
        // Only the app: its name where the sender goes, the time on the
        // app line, and a hint instead of the message.
        const NotifApps::Identity id = NotifApps::Resolve(mNotification->getAppId(),
                mNotification->getCategory());
        Unicode::fromUTF8(reinterpret_cast<const uint8_t *>(privateName(id, mNotification->getCategory())),
                titleBuffer, TITLE_SIZE);
        titleBuffer[TITLE_SIZE - 1] = 0;
        title.invalidate();
        fillAppLine(nullptr);

        Unicode::fromUTF8(reinterpret_cast<const uint8_t *>(kPrivateHint), bodyFullBuffer, BODY_FULL_SIZE);
        bodyFullBuffer[BODY_FULL_SIZE - 1] = 0;
        body.setColor(grey(128));
        bodyClip.invalidate();
        return;
    }

    // Only the app: its name in the title (fillSourceApp), its icon in the
    // middle and a hint instead of the sender and the message.
    title.invalidate();
    title.setVisible(false);
    senderIcon.invalidate();
    senderIcon.setVisible(false);
    appIcon.setXY(kIconX, kHiddenIconY);
    appIcon.setVisible(mIconId != BITMAP_INVALID);
    appIcon.invalidate();

    Unicode::fromUTF8(reinterpret_cast<const uint8_t *>(kPrivateHint), bodyFullBuffer, BODY_FULL_SIZE);
    bodyFullBuffer[BODY_FULL_SIZE - 1] = 0;
    bodyClip.invalidate();
    mBodyY = kHiddenHintY;
    mBodyH = 2 * kLineH + 2;
    bodyClip.setPosition(kTextX, mBodyY, kTextW, mBodyH);
    body.setPosition(0, 0, kTextW, mBodyH);
    body.setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_ITALIC_18));
    body.setColor(grey(128));
    bodyClip.invalidate();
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
        } else if (mNotification->getAppId() == "una.sleep") {
            // The watch's own morning report: open its screens.
            mNotification->markAsRead();
            presenter->openSleepReport();
            application().gotoGlancesScreenNoTransition();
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
    senderIcon.invalidate();
    headTitle.invalidate();
    appLine.invalidate();
    accentRule.invalidate();
    sideBar.invalidate();
    title.invalidate();
    body.invalidate();
    bodyClip.invalidate();
    sideBar.setVisible(false);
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
    senderIcon.setVisible(false);
    headTitle.setVisible(false);
    appLine.setVisible(false);
    accentRule.setVisible(false);
    title.setVisible(true);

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
            // A char string: Unicode::snprintf("%s") takes UnicodeChar strings only.
            Unicode::strncpy(labelMuteBuffer, incoming ? "Silence" : "Back", LABELMUTE_SIZE);
            labelMuteBuffer[LABELMUTE_SIZE - 1] = 0;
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

            if (mDense) {
                // The app in the title; icon and sender; then the message.
                // showSingle() places the sender line.
                headTitle.setVisible(true);
            } else {
                // Icon on top, sender, app and time, then the message.
                appLine.setVisible(true);
                accentRule.setVisible(true);
                if (mIconId != BITMAP_INVALID) {
                    appIcon.setXY(kIconX, kClassicIconY);
                    appIcon.setVisible(true);
                }
            }
            if (mDense ? senderIconId() == BITMAP_INVALID : mIconId == BITMAP_INVALID) {
                // No free dynamic bitmap slot: fall back to the category icon.
                imageMessage.setVisible(category != PhoneNotification::Category::EMAIL &&
                        category != PhoneNotification::Category::MISSED_CALL);
                imageEmail.setVisible(category == PhoneNotification::Category::EMAIL);
                imageCallMissed.setVisible(category == PhoneNotification::Category::MISSED_CALL);
                imageMessage.setXY(kCallImageX, 0);
                imageEmail.setXY(kCallImageX, 0);
                imageCallMissed.setXY(kCallImageX, 0);
                headTitle.setVisible(false);
            }

            if (mDense) {
                title.setPosition(kSenderTextX, kSenderY, kTextW - 30, 24);
                title.setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_SEMIBOLD_18_L));
                mBodyY = kDenseBodyY;
                mBodyH = kDenseBodyLines * kLineH + 2;
            } else {
                title.setPosition(kTextX, kClassicTitleY, kTextW, 24);
                title.setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_SEMIBOLD_18));
                mBodyY = kClassicBodyY;
                mBodyH = kClassicBodyLines * kLineH + 2;
            }
            title.setLinespacing(0);
            title.setColor(grey(255));
            // The window shows four or six lines; the text inside is as
            // tall as it needs (layoutBody) and moves up as it is scrolled.
            bodyClip.setPosition(kTextX, mBodyY, kTextW, mBodyH);
            body.setPosition(0, -mScrollY, kTextW, mBodyH);
            body.setWideTextAction(WIDE_TEXT_WORDWRAP);
            body.setLinespacing(kLineSpacing);
            body.setColor(grey(192));
            body.setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_SEMIBOLD_18_L));
            break;
    }

    background.invalidate();
    appIcon.invalidate();
    senderIcon.invalidate();
    headTitle.invalidate();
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
    selBar.setVisible(false);
    selRuleTop.setVisible(false);
    selRuleBottom.setVisible(false);
    listHeader.setVisible(false);
    rowSnippet.setVisible(false);
    sideBar.setVisible(false);
    for (uint8_t i = 0; i < kMaxSlots; ++i) {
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
    appIcon.setVisible(false);
    senderIcon.setVisible(false);
    appLine.setVisible(false);
    accentRule.setVisible(false);
    headTitle.setVisible(mDense);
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
    const ListGeom &g = listGeom(mDense);

    if (mDense) {
        // The title counts them, in the menus' style: "3 NEW".
        std::snprintf(mUtf8, sizeof(mUtf8), "%u new", (unsigned)mBurstCount);
        setHead(mUtf8);

        // The side bar shows where the selection is among them.
        sideBar.setCount(mBurstCount);
        sideBar.setActiveId(static_cast<uint16_t>(mSelected));
        sideBar.setVisible(true);
        sideBar.invalidate();
    } else {
        // Short: at this height the round display is 110 px wide, and
        // "3 notifications" lost its first and last letters to the edge.
        std::snprintf(mUtf8, sizeof(mUtf8), "%u new", (unsigned)mBurstCount);
        Unicode::fromUTF8(reinterpret_cast<const uint8_t *>(mUtf8), listHeaderBuffer, LISTHEADER_SIZE);
        listHeaderBuffer[LISTHEADER_SIZE - 1] = 0;
        listHeader.setVisible(true);
        listHeader.invalidate();
    }

    // The arcs say which way there is more only where no side bar does.
    buttons.setL1((!mDense && mSelected > 0) ? Buttons::WHITE : Buttons::NONE);
    buttons.setL2((!mDense && mSelected + 1 < mBurstCount) ? Buttons::WHITE : Buttons::NONE);

    for (uint8_t slot = 0; slot < kMaxSlots; ++slot) {
        const int idx = mSelected + static_cast<int>(slot) - g.center;
        const bool used = slot < g.slots && idx >= 0 && idx < mBurstCount;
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
        mUtf8[0] = 0;
        if (!hidden) {
            NotifApps::SanitizeUtf8(n->getTitle().c_str(), mUtf8, sizeof(mUtf8));
        }
        if (mUtf8[0] == 0) {
            std::snprintf(mUtf8, sizeof(mUtf8), "%s", privateName(id, n->getCategory()));
        }
        Unicode::fromUTF8(reinterpret_cast<const uint8_t *>(mUtf8), rowBuffer[slot], ROW_SIZE);
        rowBuffer[slot][ROW_SIZE - 1] = 0;
        rowText[slot].setVisible(true);
        rowText[slot].invalidate();

        NotifApps::ComposeIcon(id, mRowPixels[slot], NotifApps::kIconSmallWH);
        rowIcon[slot].setVisible(mRowIconId[slot] != BITMAP_INVALID);
        rowIcon[slot].invalidate();

        if (slot == g.center) {
            if (!mDense) {
                selBar.setColor(accentColor(id.accent));
                selRuleTop.setVisible(true);
                selRuleBottom.setVisible(true);
            }
            selBar.setVisible(true);
            selBar.invalidate();

            // Snippet: the message, or the subtitle when there is no message;
            // the hint while private.
            const std::string &src = n->getMsg().empty() ? n->getSubTitle() : n->getMsg();
            NotifApps::SanitizeUtf8(hidden ? kPrivateHint : src.c_str(), mUtf8, sizeof(mUtf8));
            if (!hidden && mUtf8[0] == 0) {
                // No drawable text: name the attachment, as in full screen.
                std::snprintf(mUtf8, sizeof(mUtf8), "%s", NotifApps::MediaPlaceholder(src.c_str()));
            }
            rowSnippet.setColor(grey((hidden && !mDense) ? 128 : 192));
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
