#include <gui/containers/MenuGlancesCenterItem.hpp>

MenuGlancesCenterItem::MenuGlancesCenterItem()
{

}

void MenuGlancesCenterItem::initialize()
{
    MenuGlancesCenterItemBase::initialize();
}

void MenuGlancesCenterItem::setNotifications(uint32_t count, const std::shared_ptr<PhoneNotification> &latest)
{
    if (!contains(notification)) {
        add(notification);
    }

    notification.setVisible(true);
    notification.setLatest(count, latest);
    notification.invalidate();
}

void MenuGlancesCenterItem::setSleepHrv(uint16_t msX10, uint8_t valid, uint16_t asleepMin)
{
    using namespace Gui::Config;
    if (!mHrvReady) {
        mHrvReady = true;
        hrvBox.setPosition(0, 0, 240, 60);
        hrvValue.setPosition(20, 0, 120, 38);
        hrvValue.setTypedText(touchgfx::TypedText(T_TMP_SEMIBOLD_30_R));
        hrvValue.setWildcard(hrvValueBuf);
        hrvValue.setColor(Color::TEAL);
        hrvValue.setLinespacing(0);
        hrvUnit.setPosition(144, 12, 60, 26);
        hrvUnit.setTypedText(touchgfx::TypedText(T_TMP_REGULAR_18_L));
        hrvUnit.setWildcard(hrvUnitBuf);
        hrvUnit.setColor(Color::GRAY);
        hrvUnit.setLinespacing(0);
        touchgfx::Unicode::strncpy(hrvUnitBuf, "ms", 4);
        hrvNote.setPosition(20, 36, 200, 24);
        hrvNote.setTypedText(touchgfx::TypedText(T_TMP_REGULAR_18));
        hrvNote.setWildcard(hrvNoteBuf);
        hrvNote.setColor(Color::YELLOW_DARK);
        hrvNote.setLinespacing(0);
        hrvBox.add(hrvValue);
        hrvBox.add(hrvUnit);
        hrvBox.add(hrvNote);
    }
    if (!contains(hrvBox)) {
        add(hrvBox);
    }
    if (asleepMin != 0) {
        // The night the sleep report has for this morning: time asleep, the
        // figure everything else on the report hangs from.
        touchgfx::Unicode::snprintf(hrvValueBuf, 8, "%uh %02um", static_cast<unsigned>(asleepMin / 60u),
                                    static_cast<unsigned>(asleepMin % 60u));
        touchgfx::Unicode::strncpy(hrvNoteBuf, "last night", 24);
        hrvValue.setPosition(0, 0, 240, 38);
        hrvValue.setTypedText(touchgfx::TypedText(T_TMP_SEMIBOLD_30));
        hrvNote.setTypedText(touchgfx::TypedText(T_TMP_ITALIC_18));
        hrvNote.setColor(Color::WHITE);
        hrvUnit.setVisible(false);
    } else if (msX10 != 0) {
        hrvValue.setPosition(20, 0, 120, 38);
        hrvValue.setTypedText(touchgfx::TypedText(T_TMP_SEMIBOLD_30_R));
        hrvNote.setTypedText(touchgfx::TypedText(T_TMP_REGULAR_18));
        hrvNote.setColor(Color::YELLOW_DARK);
        touchgfx::Unicode::snprintf(hrvValueBuf, 8, "%u", static_cast<unsigned>((msX10 + 5) / 10));
        touchgfx::Unicode::strncpy(hrvNoteBuf, "last night - beta", 24);
        hrvUnit.setVisible(true);
    } else {
        hrvValue.setPosition(20, 0, 120, 38);
        hrvValue.setTypedText(touchgfx::TypedText(T_TMP_SEMIBOLD_30_R));
        hrvNote.setTypedText(touchgfx::TypedText(T_TMP_REGULAR_18));
        hrvNote.setColor(Color::YELLOW_DARK);
        touchgfx::Unicode::strncpy(hrvValueBuf, "--", 8);
        touchgfx::Unicode::strncpy(hrvNoteBuf, valid ? "too few readings" : "no night yet - beta", 24);
        hrvUnit.setVisible(false);
    }
    hrvBox.setVisible(true);
    hrvBox.invalidate();
}
