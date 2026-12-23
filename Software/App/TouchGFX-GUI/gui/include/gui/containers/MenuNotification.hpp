#ifndef MENUNOTIFICATION_HPP
#define MENUNOTIFICATION_HPP

#include <gui_generated/containers/MenuNotificationBase.hpp>
#include <touchgfx/widgets/Box.hpp>
#include <touchgfx/widgets/Image.hpp>
#include <touchgfx/widgets/TextAreaWithWildcard.hpp>
#if !defined(SIMULATOR)
#include "NotificationApps.hpp"
#else // defined(SIMULATOR)
#include "../../../../Libs/Header/Components/Shared/NotificationApps.hpp"
#endif // defined(SIMULATOR)

/**
 * The notifications the phone still holds, newest first, under
 * Glances > Notifications.
 *
 * Each row has the icon of the app that sent it and the sender. The selected
 * one sits on the menus' bar across the middle with two lines of its text
 * under the sender; the bar is teal for one not read yet and grey for one
 * read to the end. "Clear All" is the entry above the newest.
 *
 * The rows are drawn here rather than by the generated scroll wheel, whose
 * items have one line and the category icon only; the wheel stays empty.
 */
class MenuNotification : public MenuNotificationBase
{
public:
    MenuNotification();
    virtual ~MenuNotification();

    virtual void initialize();

    /// Frees the row icons; from the screen's tearDownScreen().
    void releaseIcons();

    /// Entries on the list: the notifications plus "Clear All"; 0 when empty.
    int16_t getNumberOfItems();

    enum Backgroung {
        BACKGROUNG_NONE = 0,
        BACKGROUNG_GREEN,
        BACKGROUNG_GRAY,
    };
    void setBackground(Backgroung bckg);

    void setList(const std::vector<std::shared_ptr<PhoneNotification>> &list);
    void setTime(const std::tm &time);
    /// Times as "4:05 PM" rather than "16:05" (the clock format setting).
    void set12Hour(bool on) { m12Hour = on; }

    void selectNext();
    void selectPrev();
    void selectItem(int16_t itemIndex);
    void selectItemUid(uint32_t uid);
    /// 0 is "Clear All"; 1 the newest notification.
    uint16_t getSelectedItem();
    uint32_t getUidOfSelectedItem();

    /**
     * @brief   When the selected notification arrived, for the screen's
     *          title: "4:05 PM" today, "SUN 4:05p" another day.
     * @retval  false when "Clear All" is selected or the list is empty.
     */
    bool formatSelectedWhen(touchgfx::Unicode::UnicodeChar *buf, uint16_t size) const;

    /**
     * @brief   Who a notification is from, as the list writes it: the sender
     *          without what the font cannot draw; the app's name, or the kind
     *          of notification, when that leaves nothing.
     * @retval  The app, for its icon.
     */
    static NotifApps::Identity Describe(const PhoneNotification &n, char *sender, size_t size);

protected:
    const std::vector<std::shared_ptr<PhoneNotification>> *mpList = nullptr;
    std::tm mTime {};
    bool m12Hour = false;
    int16_t mSelected = 1;

    /// The notification of entry 1..N (newest first); nullptr otherwise.
    std::shared_ptr<PhoneNotification> at(int16_t entry) const;
    int16_t count() const;
    void layout();

    // One row above the selection, the selected one, two below.
    static const uint8_t kSlots = 4;
    static const uint8_t kCenterSlot = 1;
    static const uint16_t ROW_SIZE = 48;
    static const uint16_t SNIPPET_SIZE = 120;
    touchgfx::Box selBar;
    touchgfx::Image rowIcon[kSlots];
    touchgfx::TextAreaWithOneWildcard rowText[kSlots];
    touchgfx::Unicode::UnicodeChar rowBuffer[kSlots][ROW_SIZE] {};
    touchgfx::TextAreaWithOneWildcard rowSnippet;
    touchgfx::Unicode::UnicodeChar rowSnippetBuffer[SNIPPET_SIZE] {};
    uint8_t mRowPixels[kSlots][NotifApps::kIconSmallWH * NotifApps::kIconSmallWH] {};
    touchgfx::BitmapId mRowIconId[kSlots] = {touchgfx::BITMAP_INVALID,
            touchgfx::BITMAP_INVALID, touchgfx::BITMAP_INVALID,
            touchgfx::BITMAP_INVALID};
    char mUtf8[400] {};     ///< Scratch for sanitised UTF-8.
};

#endif // MENUNOTIFICATION_HPP
