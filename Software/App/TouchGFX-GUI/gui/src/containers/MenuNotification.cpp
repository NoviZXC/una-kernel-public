#include <gui/containers/MenuNotification.hpp>
#include <touchgfx/Color.hpp>
#include <cstdio>
#include <cstring>

namespace {
// The same column and rows as the popup's list: the text stays clear of the
// button hints on both edges, the last row is inset to follow the circle.
constexpr int16_t kTextX = 35;
constexpr int16_t kTextW = 170;
constexpr int16_t kRowH = 24;
constexpr int16_t kLineSpacing = -2;
constexpr int16_t kLineH = 24 + kLineSpacing;
constexpr int16_t kSelY = 84;
constexpr int16_t kSelH = 72;
struct RowGeom { int16_t y; int16_t iconX; int16_t textX; int16_t textW; };
constexpr RowGeom kRows[4] = {
    {kSelY - kRowH - 8,             kTextX, kTextX + 30, kTextW - 30},
    {kSelY + 2,                     kTextX, kTextX + 30, kTextW - 30},
    {kSelY + kSelH + 4,             kTextX, kTextX + 30, kTextW - 30},
    {kSelY + kSelH + 4 + kRowH + 2, 48, 78, 114},
};

touchgfx::colortype grey(uint8_t v)
{
    return touchgfx::Color::getColorFromRGB(v, v, v);
}

// The app's name, or what kind of notification it is when the watch does
// not know the app.
const char *sourceName(const NotifApps::Identity &id, PhoneNotification::Category c)
{
    if (id.name != nullptr) {
        return id.name;
    }
    switch (c) {
        case PhoneNotification::Category::EMAIL:         return "Email";
        case PhoneNotification::Category::MISSED_CALL:   return "Missed call";
        case PhoneNotification::Category::INCOMING_CALL:
        case PhoneNotification::Category::ACTIVE_CALL:   return "Call";
        case PhoneNotification::Category::MESSAGE:       return "Message";
        default:                                         return "Notification";
    }
}
} // namespace

MenuNotification::MenuNotification()
{
}

MenuNotification::~MenuNotification()
{
    releaseIcons();
}

void MenuNotification::initialize()
{
    MenuNotificationBase::initialize();
    buttons.setL1(Buttons::NONE);
    buttons.setL2(Buttons::NONE);
    buttons.setR1(Buttons::NONE);
    buttons.setR2(Buttons::WHITE);

    // The generated wheel and its bar pictures are not used.
    wheel.setNumberOfItems(0);
    wheel.setVisible(false);
    backgroungGreen.setVisible(false);
    backgroungGray.setVisible(false);

    // Under the side bar and the buttons, which overlap its ends.
    selBar.setPosition(16, kSelY, 208, kSelH);
    selBar.setVisible(false);
    insert(&backgroungGreen, selBar);

    for (uint8_t i = 0; i < kSlots; ++i) {
        mRowIconId[i] = Bitmap::dynamicBitmapCreateExternal(NotifApps::kIconSmallWH,
                NotifApps::kIconSmallWH, mRowPixels[i], Bitmap::ABGR2222);
        rowIcon[i].setXY(kRows[i].iconX, kRows[i].y + 1);
        if (mRowIconId[i] != BITMAP_INVALID) {
            rowIcon[i].setBitmap(Bitmap(mRowIconId[i]));
        }
        rowIcon[i].setVisible(false);
        add(rowIcon[i]);

        rowText[i].setPosition(kRows[i].textX, kRows[i].y, kRows[i].textW, 24);
        rowText[i].setColor(i == kCenterSlot ? grey(255) : grey(192));
        rowText[i].setWideTextAction(WIDE_TEXT_WORDWRAP_ELLIPSIS);
        rowText[i].setWildcard(rowBuffer[i]);
        rowText[i].setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_SEMIBOLD_18_L));
        rowText[i].setVisible(false);
        add(rowText[i]);
    }
    rowSnippet.setPosition(kTextX, kSelY + 2 + kRowH, kTextW, 2 * kLineH + 2);
    rowSnippet.setLinespacing(kLineSpacing);
    rowSnippet.setColor(grey(192));
    rowSnippet.setWideTextAction(WIDE_TEXT_WORDWRAP_ELLIPSIS);
    rowSnippet.setWildcard(rowSnippetBuffer);
    rowSnippet.setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_SEMIBOLD_18_L));
    rowSnippet.setVisible(false);
    add(rowSnippet);
}

void MenuNotification::releaseIcons()
{
    for (uint8_t i = 0; i < kSlots; ++i) {
        rowIcon[i].setVisible(false);
        if (mRowIconId[i] != BITMAP_INVALID) {
            Bitmap::dynamicBitmapDelete(mRowIconId[i]);
            mRowIconId[i] = BITMAP_INVALID;
        }
    }
}

int16_t MenuNotification::count() const
{
    return mpList == nullptr ? 0 : static_cast<int16_t>(mpList->size());
}

int16_t MenuNotification::getNumberOfItems()
{
    return count() == 0 ? 0 : static_cast<int16_t>(count() + 1);
}

std::shared_ptr<PhoneNotification> MenuNotification::at(int16_t entry) const
{
    if (entry < 1 || entry > count()) {
        return nullptr;
    }
    // The model keeps them in arrival order; the list shows the newest first.
    return mpList->at(static_cast<size_t>(count() - entry));
}

void MenuNotification::setBackground(Backgroung bckg)
{
    selBar.setVisible(bckg != BACKGROUNG_NONE);
    // The menus' teal for one not read yet, grey once read to the end.
    selBar.setColor(bckg == BACKGROUNG_GRAY ? grey(85)
                                            : touchgfx::Color::getColorFromRGB(0, 85, 85));
    selBar.invalidate();
}

void MenuNotification::setList(const std::vector<std::shared_ptr<PhoneNotification>> &list)
{
    // Stay on the notification that was selected, when it is still there.
    const uint32_t uid = getUidOfSelectedItem();
    const bool onClearAll = mpList != nullptr && mSelected == 0;

    mpList = &list;
    mSelected = 1;
    if (onClearAll) {
        mSelected = 0;
    } else if (uid != 0) {
        for (int16_t e = 1; e <= count(); ++e) {
            if (at(e)->getUid() == uid) {
                mSelected = e;
                break;
            }
        }
    }
    layout();
}

void MenuNotification::setTime(const std::tm &time)
{
    mTime = time;
}

void MenuNotification::selectNext()
{
    if (mSelected < count()) {
        mSelected++;
        layout();
    }
}

void MenuNotification::selectPrev()
{
    if (count() > 0 && mSelected > 0) {
        mSelected--;
        layout();
    }
}

void MenuNotification::selectItem(int16_t itemIndex)
{
    if (itemIndex >= 0 && itemIndex <= count()) {
        mSelected = itemIndex;
        layout();
    }
}

void MenuNotification::selectItemUid(uint32_t uid)
{
    if (uid == 0) {
        return;
    }
    for (int16_t e = 1; e <= count(); ++e) {
        if (at(e)->getUid() == uid) {
            mSelected = e;
            layout();
            return;
        }
    }
}

uint16_t MenuNotification::getSelectedItem()
{
    return static_cast<uint16_t>(mSelected);
}

uint32_t MenuNotification::getUidOfSelectedItem()
{
    const std::shared_ptr<PhoneNotification> n = at(mSelected);
    return n ? n->getUid() : 0;
}

bool MenuNotification::formatSelectedWhen(touchgfx::Unicode::UnicodeChar *buf, uint16_t size) const
{
    const std::shared_ptr<PhoneNotification> n = at(mSelected);
    if (!n || buf == nullptr || size == 0) {
        return false;
    }

    const std::tm ts = n->getTimestamp();
    const unsigned hour = static_cast<unsigned>(ts.tm_hour) % 24U;
    const unsigned min = static_cast<unsigned>(ts.tm_min) % 60U;

    char text[24];
    if (mTime.tm_year == ts.tm_year && mTime.tm_mon == ts.tm_mon && mTime.tm_mday == ts.tm_mday) {
        // Today: the time alone.
        if (m12Hour) {
            std::snprintf(text, sizeof(text), "%u:%02u %s",
                    (hour % 12U == 0) ? 12U : hour % 12U, min, hour >= 12U ? "PM" : "AM");
        } else {
            std::snprintf(text, sizeof(text), "%02u:%02u", hour, min);
        }
    } else {
        // Another day: the weekday in front, worked out from the date, and
        // the short form of the time; the title has room for eleven letters.
        static const char *const kDays[7] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
        static const int kShift[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
        int y = ts.tm_year + 1900;
        const int m = (ts.tm_mon % 12 + 12) % 12;
        if (m < 2) {
            y -= 1;
        }
        const int wd = ((y + y / 4 - y / 100 + y / 400 + kShift[m] + ts.tm_mday) % 7 + 7) % 7;
        if (m12Hour) {
            std::snprintf(text, sizeof(text), "%s %u:%02u%c", kDays[wd],
                    (hour % 12U == 0) ? 12U : hour % 12U, min, hour >= 12U ? 'p' : 'a');
        } else {
            std::snprintf(text, sizeof(text), "%s %02u:%02u", kDays[wd], hour, min);
        }
    }
    touchgfx::Unicode::strncpy(buf, text, size);
    buf[size - 1] = 0;
    return true;
}

NotifApps::Identity MenuNotification::Describe(const PhoneNotification &n, char *sender, size_t size)
{
    const NotifApps::Identity id = NotifApps::Resolve(n.getAppId(), n.getCategory());
    if (NotifApps::SanitizeUtf8(n.getTitle().c_str(), sender, size) == 0) {
        std::snprintf(sender, size, "%s", sourceName(id, n.getCategory()));
    }
    return id;
}

void MenuNotification::layout()
{
    const int16_t num = count();

    invalidate();
    textNoNotification.setVisible(num == 0);
    sideBar.setVisible(num > 0);
    if (num == 0) {
        setBackground(BACKGROUNG_NONE);
        rowSnippet.setVisible(false);
        for (uint8_t i = 0; i < kSlots; ++i) {
            rowIcon[i].setVisible(false);
            rowText[i].setVisible(false);
        }
        buttons.setL1(Buttons::NONE);
        buttons.setL2(Buttons::NONE);
        buttons.setR1(Buttons::NONE);
        invalidate();
        return;
    }
    if (mSelected > num) {
        mSelected = num;
    }

    sideBar.setCircular(false);
    sideBar.setCount(static_cast<uint16_t>(num + 1));
    sideBar.setActiveId(static_cast<uint16_t>(mSelected));
    // No L1/L2 arcs, as in the other menus: next to them the side bar's
    // handle read as a third button.
    buttons.setL1(Buttons::NONE);
    buttons.setL2(Buttons::NONE);
    buttons.setR1(Buttons::AMBER);

    rowSnippet.setVisible(false);
    for (uint8_t slot = 0; slot < kSlots; ++slot) {
        const int16_t entry = static_cast<int16_t>(mSelected + slot - kCenterSlot);
        const bool selected = slot == kCenterSlot;
        rowIcon[slot].setVisible(false);
        rowText[slot].setVisible(false);
        if (entry < 0 || entry > num) {
            continue;
        }

        // The rows left of the icon column when there is no icon.
        rowText[slot].setPosition(kRows[slot].textX, kRows[slot].y, kRows[slot].textW, 24);
        rowText[slot].setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_SEMIBOLD_18_L));

        if (entry == 0) {
            // "Clear All": centred, and in the middle of the bar when selected.
            Unicode::snprintf(rowBuffer[slot], ROW_SIZE, "%s",
                    touchgfx::TypedText(T_TEXT_CLEAR_ALL).getText());
            rowText[slot].setTypedText(touchgfx::TypedText(T_TMP_MONTSERRAT_SEMIBOLD_18));
            rowText[slot].setColor(grey(selected ? 255 : 170));
            rowText[slot].setPosition(kTextX, selected ? kSelY + (kSelH - 24) / 2 : kRows[slot].y,
                    kTextW, 24);
            rowText[slot].setVisible(true);
            if (selected) {
                setBackground(BACKGROUNG_GREEN);
            }
            continue;
        }

        const std::shared_ptr<PhoneNotification> n = at(entry);
        const NotifApps::Identity id = Describe(*n, mUtf8, sizeof(mUtf8));
        Unicode::fromUTF8(reinterpret_cast<const uint8_t *>(mUtf8), rowBuffer[slot], ROW_SIZE);
        rowBuffer[slot][ROW_SIZE - 1] = 0;
        // One opened and read to the end is dimmer than one still to read.
        rowText[slot].setColor(grey((selected || !n->isRead()) ? 255 : 170));
        rowText[slot].setVisible(true);

        if (mRowIconId[slot] != BITMAP_INVALID) {
            NotifApps::ComposeIcon(id, mRowPixels[slot], NotifApps::kIconSmallWH);
            rowIcon[slot].setVisible(true);
        }

        if (!selected) {
            continue;
        }
        setBackground(n->isRead() ? BACKGROUNG_GRAY : BACKGROUNG_GREEN);

        // Two lines of what it says.
        switch (n->getCategory()) {
            case PhoneNotification::Category::ACTIVE_CALL:
                Unicode::snprintf(rowSnippetBuffer, SNIPPET_SIZE, "%s",
                        touchgfx::TypedText(T_TEXT_ACTIVE_CALL).getText());
                break;
            case PhoneNotification::Category::INCOMING_CALL:
                Unicode::snprintf(rowSnippetBuffer, SNIPPET_SIZE, "%s",
                        touchgfx::TypedText(T_TEXT_INCOMING_CALL).getText());
                break;
            case PhoneNotification::Category::MISSED_CALL:
                Unicode::snprintf(rowSnippetBuffer, SNIPPET_SIZE, "%s",
                        touchgfx::TypedText(T_TEXT_MISSED_CALL).getText());
                break;
            default: {
                // The message; the subject or group when there is no message.
                const std::string &src = n->getMsg().empty() ? n->getSubTitle() : n->getMsg();
                if (NotifApps::SanitizeUtf8(src.c_str(), mUtf8, sizeof(mUtf8)) == 0) {
                    // A photo or voice note without text, or a script the
                    // font lacks: say so instead of an empty row.
                    std::snprintf(mUtf8, sizeof(mUtf8), "%s", NotifApps::MediaPlaceholder(src.c_str()));
                }
                for (char *c = mUtf8; *c; ++c) {
                    if (*c == '\n') {
                        *c = ' ';
                    }
                }
                Unicode::fromUTF8(reinterpret_cast<const uint8_t *>(mUtf8), rowSnippetBuffer, SNIPPET_SIZE);
                break;
            }
        }
        rowSnippetBuffer[SNIPPET_SIZE - 1] = 0;
        rowSnippet.setVisible(true);
    }
    invalidate();
}
