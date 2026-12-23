#include <gui/containers/MenuGlancesCenterItemNotification.hpp>
#include <gui/containers/MenuNotification.hpp>
#include <texts/TextKeysAndLanguages.hpp>
#include <touchgfx/Color.hpp>
#include <cstdio>

namespace {
// The row under the title, between the side bar and the button arcs.
constexpr int16_t kRowX = 28;
constexpr int16_t kRowW = 184;
constexpr int16_t kRowY = 31;
constexpr int16_t kRowH = 24;
constexpr int16_t kGap = 6;     ///< Icon to sender, and sender to "+N".

touchgfx::colortype grey(uint8_t v)
{
    return touchgfx::Color::getColorFromRGB(v, v, v);
}

int16_t widthOf(TypedTextId text, const touchgfx::Unicode::UnicodeChar *wildcard)
{
    touchgfx::TypedText t(text);
    return static_cast<int16_t>(t.getFont()->getStringWidth(t.getText(), wildcard));
}
} // namespace

MenuGlancesCenterItemNotification::MenuGlancesCenterItemNotification()
{
    // The three category icons with a counter each are not used.
    valueCall.setVisible(false);
    valueEmail.setVisible(false);
    valueMessage.setVisible(false);
    imageCall.setVisible(false);
    imageEmail.setVisible(false);
    imageMessage.setVisible(false);

    icon.setVisible(false);
    add(icon);

    // Montserrat: of the watch's fonts it is the one with accents, and the
    // one the sender's name is cleaned up for (NotifApps::SanitizeUtf8). In
    // Poppins "Análisis" came out as "An?lisis".
    sender.setColor(grey(255));
    sender.setLinespacing(0);
    sender.setWideTextAction(touchgfx::WIDE_TEXT_WORDWRAP_ELLIPSIS);
    sender.setWildcard(senderBuffer);
    sender.setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_SEMIBOLD_18_L));
    sender.setVisible(false);
    add(sender);

    more.setColor(grey(170));
    more.setLinespacing(0);
    more.setWildcard(moreBuffer);
    more.setTypedText(touchgfx::TypedText(T_TMP_REGULAR_18_L));
    more.setVisible(false);
    add(more);
}

MenuGlancesCenterItemNotification::~MenuGlancesCenterItemNotification()
{
    if (mIconId != touchgfx::BITMAP_INVALID) {
        touchgfx::Bitmap::dynamicBitmapDelete(mIconId);
        mIconId = touchgfx::BITMAP_INVALID;
    }
}

void MenuGlancesCenterItemNotification::initialize()
{
    MenuGlancesCenterItemNotificationBase::initialize();
}

void MenuGlancesCenterItemNotification::setLatest(uint32_t count, const std::shared_ptr<PhoneNotification> &latest)
{
    invalidate();
    icon.setVisible(false);
    more.setVisible(false);
    sender.setVisible(true);

    if (count == 0 || !latest) {
        touchgfx::Unicode::strncpy(senderBuffer, "None", SENDER_SIZE);
        sender.setColor(grey(170));
        sender.setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_SEMIBOLD_18));
        sender.setPosition(kRowX, kRowY, kRowW, kRowH);
        invalidate();
        return;
    }

    char utf8[SENDER_SIZE * 2];
    const NotifApps::Identity id = MenuNotification::Describe(*latest, utf8, sizeof(utf8));
    touchgfx::Unicode::fromUTF8(reinterpret_cast<const uint8_t *>(utf8), senderBuffer, SENDER_SIZE);
    senderBuffer[SENDER_SIZE - 1] = 0;
    sender.setColor(grey(255));
    sender.setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_SEMIBOLD_18_L));

    // The icon's bitmap is made on first use: the wheel keeps two of these
    // containers and often shows neither.
    if (mIconId == touchgfx::BITMAP_INVALID) {
        mIconId = touchgfx::Bitmap::dynamicBitmapCreateExternal(NotifApps::kIconSmallWH,
                NotifApps::kIconSmallWH, mIconPixels, touchgfx::Bitmap::ABGR2222);
        if (mIconId != touchgfx::BITMAP_INVALID) {
            icon.setBitmap(touchgfx::Bitmap(mIconId));
        }
    }
    const bool hasIcon = mIconId != touchgfx::BITMAP_INVALID;
    if (hasIcon) {
        NotifApps::ComposeIcon(id, mIconPixels, NotifApps::kIconSmallWH);
    }

    int16_t moreW = 0;
    if (count > 1) {
        const unsigned rest = count - 1 < 99 ? count - 1 : 99;
        touchgfx::Unicode::snprintf(moreBuffer, MORE_SIZE, "+%u", rest);
        moreW = widthOf(T_TMP_REGULAR_18_L, moreBuffer);
    }

    // Icon, sender and "+N" together in the middle of the row; a long name
    // gives way before the other two.
    const int16_t iconW = hasIcon ? static_cast<int16_t>(NotifApps::kIconSmallWH + kGap) : 0;
    const int16_t tailW = moreW > 0 ? static_cast<int16_t>(moreW + kGap) : 0;
    int16_t nameW = static_cast<int16_t>(widthOf(T_TMP_MONTSERRAT_SEMIBOLD_18_L, senderBuffer) + 2);
    if (nameW > kRowW - iconW - tailW) {
        nameW = static_cast<int16_t>(kRowW - iconW - tailW);
    }
    int16_t x = static_cast<int16_t>(kRowX + (kRowW - iconW - nameW - tailW) / 2);
    if (hasIcon) {
        icon.setXY(x, kRowY + 1);
        icon.setVisible(true);
        x = static_cast<int16_t>(x + iconW);
    }
    sender.setPosition(x, kRowY, nameW, kRowH);
    if (moreW > 0) {
        more.setPosition(static_cast<int16_t>(x + nameW + kGap), kRowY, static_cast<int16_t>(moreW + 2), kRowH);
        more.setVisible(true);
    }
    invalidate();
}
