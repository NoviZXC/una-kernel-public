#ifndef PHONENOTIFICATIONVIEW_HPP
#define PHONENOTIFICATIONVIEW_HPP

#include <gui_generated/phonenotification_screen/PhoneNotificationViewBase.hpp>
#include <gui/phonenotification_screen/PhoneNotificationPresenter.hpp>
#include <touchgfx/containers/Container.hpp>
#include <touchgfx/widgets/Box.hpp>
#include <touchgfx/widgets/Image.hpp>
#include <touchgfx/widgets/TextAreaWithWildcard.hpp>
#include "NotificationApps.hpp"

/**
 * Phone notification popup.
 *
 * Two modes:
 *  - Single: one notification full screen (source-app icon, app and time,
 *    sender, four lines of text at a time). L1/L2 scroll a longer text
 *    three lines up/down; a bar on the right shows where you are.
 *    Calls always use this mode.
 *  - List: when two or more messages arrive within 30 s of each other, one
 *    row per notification, oldest at the top, the newest selected in the
 *    middle. L1/L2 move the selection, R1 opens it full screen (R2 there
 *    comes back to the list), R2 closes.
 *
 * Private notifications (Settings > Phone > Private, on by default): a
 * message first shows only the app that sent it (and, in the list, one app
 * name per row). The sender and the text appear when the wrist turns to
 * look (accelerometer, NotifApps::GlanceDetector), on the lift-to-wake
 * gesture, or on L1/L2/R1; R2 dismisses without revealing. Calls are never
 * hidden. Once revealed, the popup stays revealed until it closes.
 *
 * Time on screen grows with the text (10-25 s), starts again on a button,
 * and stands still while the face is up (NotificationFacing). Untouched,
 * a popup never stays more than 25 s, looked at or not.
 *
 * Calls are full screen too. R2 goes back to the watch while the call goes
 * on (an incoming call is silenced on the watch); the call does not come
 * back unless it changes state.
 */
class PhoneNotificationView : public PhoneNotificationViewBase
{
public:
    PhoneNotificationView();
    virtual ~PhoneNotificationView() {}
    virtual void setupScreen();
    virtual void tearDownScreen();

    /// A notification to show: on activation and when a new one arrives.
    void setNotification(std::shared_ptr<PhoneNotification> notification);

    /// List mode: the content of a notification in the list changed.
    void refresh();
    bool isListMode() const { return mMode == Mode::List; }

    void removed(uint32_t uid, bool all);
    uint32_t getUid();
    bool isCall();

    /// Private notifications on: start hidden until reveal().
    void setPrivacy(bool on);
    /// Settings > Notifications > Time on screen: seconds, 0 = automatic.
    void setScreenTime(uint8_t seconds) { mScreenTimeS = seconds; }
    /// The wrist-raise gesture or a button: show the content.
    void reveal();
    /// The face is up and steady (someone is reading): hold the popup open.
    void setFacing(bool facing);

protected:
    enum class Mode { Single, List };

    // Full-screen messages carry up to five lines, so they stay longer than
    // the old one-line strip did (5 s); see readTimeout().
    static const uint16_t skTimeout = GUI_CONFIG_MS_2_TICKS(10 * 1000);
    static const uint16_t skListTimeout = GUI_CONFIG_MS_2_TICKS(15 * 1000);
    // A private one waits longer: the wrist has to turn first.
    static const uint16_t skHiddenTimeout = GUI_CONFIG_MS_2_TICKS(20 * 1000);
    uint16_t mCounter = skTimeout;
    std::shared_ptr<PhoneNotification> mNotification;

    static const uint16_t skIncominCallPeriod = GUI_CONFIG_MS_2_TICKS(2 * 1000);
    uint16_t mIncominCallCounter = skIncominCallPeriod;

    virtual void handleTickEvent() override;
    virtual void handleKeyEvent(uint8_t key) override;

    /// Shows one notification full screen (the original popup path).
    void showSingle(std::shared_ptr<PhoneNotification> notification);
    void setCategoryStyle(PhoneNotification::Category category);
    void fillActiveCallTime();
    /// Caller, kind of call ("WhatsApp call") and, once answered, the timer.
    void fillCall();
    /// The phone's own dialer (official call pictures) rather than an app.
    static bool isPhoneApp(const NotifApps::Identity &id);
    /// How long a notification stays: longer for longer text.
    uint16_t readTimeout(const PhoneNotification &n) const;
    uint8_t mScreenTimeS = 0;   ///< 0: by the length of the text
    /// true while the face is up and the time on screen should stand still.
    bool holdForReader();
    bool mFacing = false;
    uint16_t mFacingTicks = 0;
    static const uint16_t skAfterLookTimeout = GUI_CONFIG_MS_2_TICKS(4 * 1000);
    static const uint16_t skFacingMax = GUI_CONFIG_MS_2_TICKS(25 * 1000);
    /// Longest a popup stays without a button press or a new arrival.
    static const uint16_t skMaxOpen = GUI_CONFIG_MS_2_TICKS(25 * 1000);
    uint16_t mOpenTicks = 0;
    void restartLimits();
    /// Counts the time open; true once it is past skMaxOpen.
    bool overLimit();
    /// Close by the user or by time: older unshown ones do not pop up next.
    void closeDone();
    bool isHigherPriority(PhoneNotification::Category n, PhoneNotification::Category o);

    // --- Scrolling a long message (single mode, not calls) ---
    /// Measures the text, keeps the scroll inside it, places the bar.
    void layoutBody(bool keepScroll);
    /// dir -1 up, +1 down. @return true if it moved.
    bool scrollBody(int8_t dir);
    bool canScroll() const { return mBodyMaxScroll > 0; }
    int16_t mScrollY = 0;
    int16_t mBodyMaxScroll = 0;
    uint32_t mScrollUid = 0;

    /// Fills the app line ("WhatsApp · 21:34") and composes the app icon.
    void fillSourceApp();

    // --- List mode ---
    /// Rebuilds mBurst from the model. @return true if a notification that
    /// was not in the previous burst appeared.
    bool rebuildBurst();
    void showList();
    void layoutList();
    void hideList();
    void openSelected();
    static bool isCallCategory(PhoneNotification::Category c);

    /// The private view applies to what is on screen now (never to calls).
    bool isHiddenNow() const;
    /// App name for the private view: the known app, else the category.
    static const char *privateName(const NotifApps::Identity &id,
                                   PhoneNotification::Category c);
    void fillHiddenSingle();

    bool mHidden = false;
    Mode mMode = Mode::Single;
    bool mOpenedFromList = false;
    std::shared_ptr<PhoneNotification> mBurst[NotifApps::kBurstMax];
    uint8_t mBurstCount = 0;
    int8_t mSelected = 0;

    // Single mode widgets, added on top of the generated ones so the
    // TouchGFX Designer project stays untouched.
    touchgfx::Image appIcon;
    touchgfx::TextAreaWithOneWildcard appLine;
    touchgfx::Box accentRule;
    static const uint16_t APPLINE_SIZE = 40;
    touchgfx::Unicode::UnicodeChar appLineBuffer[APPLINE_SIZE] {};

    // Replaces the generated 100-character body buffer. The phone sends up
    // to 2040 bytes of message (NotificationService asks for
    // sizeof(mBuffer) - 8); this keeps all of it, scrolled in bodyClip.
    static const uint16_t BODY_FULL_SIZE = 2100;
    touchgfx::Unicode::UnicodeChar bodyFullBuffer[BODY_FULL_SIZE] {};

    touchgfx::Container bodyClip;   ///< the visible window of the message
    touchgfx::Box scrollTrack;
    touchgfx::Box scrollThumb;

    uint8_t mIconPixels[NotifApps::kIconWH * NotifApps::kIconWH] {};
    touchgfx::BitmapId mIconId = touchgfx::BITMAP_INVALID;

    // List mode widgets: a header and five row slots around the selection
    // (two above, the selected one, two below), each with a 24 px icon.
    static const uint8_t kSlots = 5;
    static const uint8_t kCenterSlot = 2;
    static const uint16_t ROW_SIZE = 48;
    static const uint16_t SNIPPET_SIZE = 120;
    touchgfx::TextAreaWithOneWildcard listHeader;
    touchgfx::Unicode::UnicodeChar listHeaderBuffer[24] {};
    touchgfx::Box selBar;
    touchgfx::Box selRuleTop;
    touchgfx::Box selRuleBottom;
    touchgfx::Image rowIcon[kSlots];
    touchgfx::TextAreaWithOneWildcard rowText[kSlots];
    touchgfx::Unicode::UnicodeChar rowBuffer[kSlots][ROW_SIZE] {};
    touchgfx::TextAreaWithOneWildcard rowSnippet;
    touchgfx::Unicode::UnicodeChar rowSnippetBuffer[SNIPPET_SIZE] {};
    uint8_t mRowPixels[kSlots][NotifApps::kIconSmallWH * NotifApps::kIconSmallWH] {};
    touchgfx::BitmapId mRowIconId[kSlots] = {touchgfx::BITMAP_INVALID,
            touchgfx::BITMAP_INVALID, touchgfx::BITMAP_INVALID,
            touchgfx::BITMAP_INVALID, touchgfx::BITMAP_INVALID};

    static const uint16_t CALLTIME_SIZE = 12;
    touchgfx::Unicode::UnicodeChar callTimeBuffer[CALLTIME_SIZE] {};

    char mUtf8[2400] {};    ///< Scratch for sanitised UTF-8.
};

#endif // PHONENOTIFICATIONVIEW_HPP
