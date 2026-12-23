/**
 ******************************************************************************
 * @file    NotificationApps.hpp
 * @brief   Source-app identification for phone notifications.
 ******************************************************************************
 * Maps the identifier of the phone app that posted a notification (the iOS
 * bundle ID from ANCS, the Android package name from CANS) to a display name,
 * a generic glyph and an accent colour, and composes the round icon the
 * notification screens draw.
 *
 * The glyphs are generic pictograms on purpose (speech bubble, envelope,
 * camera, ...): no third-party logo is stored in the firmware. The app is
 * recognised by the glyph, the colour and its name.
 *
 * Everything here is plain C++ with no GUI or RTOS dependency, so it is
 * covered by the host tests.
 ******************************************************************************
 */

#ifndef __NOTIFICATION_APPS_HPP
#define __NOTIFICATION_APPS_HPP

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "PhoneNotification.hpp"
#include "WatchSettingsLocal.hpp"
#if !defined(SIMULATOR)
#include "IVibro.hpp"
#include "IBuzzer.hpp"
#else // defined(SIMULATOR)
#include "../../Interfaces/Components/IVibro.hpp"
#include "../../Interfaces/Components/IBuzzer.hpp"
#endif // defined(SIMULATOR)

namespace NotifApps {

/// Generic glyph families. Order matches the generated kGlyphMasks table.
enum class NotifGlyph : uint8_t {
    Generic = 0,
    Chat,
    Mail,
    Camera,
    Work,
    Video,
    Social,
    Calendar,
    Money,
    Ride,
    Music,
    Phone,
    Count
};

/// Colour with 2 bits per channel (0..3), the display's native depth.
struct Color2 {
    uint8_t r;
    uint8_t g;
    uint8_t b;
};

struct AppInfo {
    const char *id;     ///< Bundle ID (iOS) or package name (Android).
    const char *name;   ///< Name shown on the watch.
    NotifGlyph glyph;
    Color2 accent;      ///< Icon disc colour.
};

/// Longest app identifier the kernel requests from the phone (see
/// NotificationService: ANCS/CANS attribute max length).
constexpr size_t kMaxAppIdLen = 32;

constexpr uint32_t kGlyphWH = 24;                       ///< Glyph size.
constexpr uint32_t kGlyphBytes = kGlyphWH * kGlyphWH / 4; ///< 2-bit packed.
constexpr uint32_t kIconWH = 36;                        ///< Composed icon size.
constexpr uint32_t kIconSmallWH = 24;                   ///< Icon size in list rows.

extern const uint8_t kGlyphMasks[static_cast<uint8_t>(NotifGlyph::Count)][kGlyphBytes];

/**
 * @brief  Looks up a known app by its identifier.
 * @param  appId: identifier as received from the phone. It may have been cut
 *         at kMaxAppIdLen bytes; a cut identifier still matches.
 * @return The entry, or nullptr when the app is not in the table.
 */
const AppInfo *Find(std::string_view appId);

/**
 * @brief  Visual identity for a notification: the table entry when the app is
 *         known, otherwise a fallback chosen from the notification category
 *         (envelope for e-mail, handset for calls, bell for the rest) with no
 *         name.
 */
struct Identity {
    const char *name;   ///< nullptr when the app is unknown.
    NotifGlyph glyph;
    Color2 accent;
};
Identity Resolve(std::string_view appId, PhoneNotification::Category category);

/**
 * @brief  Composes a size x size ABGR2222 icon: an anti-aliased disc in the
 *         accent colour with the glyph in white (black on light accents),
 *         two thirds of the disc wide. Pixels outside the disc are fully
 *         transparent.
 * @param  out: size * size bytes.
 * @param  size: kIconWH (popup) or kIconSmallWH (list rows); 8..64.
 */
void ComposeIcon(const Identity &id, uint8_t *out, uint32_t size = kIconWH);

/// Notifications that arrive within this gap of each other are grouped.
constexpr uint32_t kBurstGapMs = 30 * 1000;
/// Most notifications the grouped list keeps.
constexpr size_t kBurstMax = 10;

/**
 * @brief  Picks the notifications that arrived as one burst: starting from
 *         the newest, each older one joins while it arrived within gapMs of
 *         the one after it. One result = show it full screen; two or more =
 *         show the list.
 * @param  rxMs: arrival time of each candidate, in any order (wrap-safe
 *         differences are not needed: the GUI clock is a 32-bit ms counter
 *         that wraps after 49 days, and a wrap only splits a burst).
 * @param  outIdx: receives up to maxItems candidate indices, oldest first.
 * @return Number of indices written.
 */
size_t SelectBurst(const uint32_t *rxMs, size_t count, uint32_t gapMs,
        size_t maxItems, uint8_t *outIdx);

/**
 * @brief  Copies UTF-8 text dropping what the watch fonts cannot draw and
 *         would otherwise show as '?': characters outside the Basic
 *         Multilingual Plane (emoji), the emoji presentation selector
 *         U+FE0F, the zero-width joiner U+200D, skin-tone modifiers and the
 *         pictographic blocks U+2600..U+27BF. Malformed sequences are dropped
 *         too.
 *         Common emoji become text emoticons instead of vanishing
 *         (U+1F602 -> "XD", U+2764 -> "<3", U+1F44D -> "(y)", see
 *         EmojiText()); a run of the same emoji gives one emoticon.
 *         Runs of spaces left behind collapse to one, runs of line breaks
 *         too (no blank lines), and the result is trimmed.
 * @param  in: NUL-terminated UTF-8.
 * @param  out: destination buffer.
 * @param  outLen: size of out, including the terminating NUL.
 * @return Bytes written, excluding the NUL.
 */
size_t SanitizeUtf8(const char *in, char *out, size_t outLen);

/**
 * @brief  The text emoticon drawn for an emoji code point, or nullptr when
 *         there is none (the emoji is dropped). ASCII only, so every watch
 *         font has the glyphs.
 */
const char *EmojiText(uint32_t cp);

/**
 * @brief  What to show for a message with no drawable text. Messaging apps
 *         put a media emoji in front of an attachment
 *         ("\xF0\x9F\x93\xB7 Photo"); the first one found names it.
 *         Otherwise "Unsupported characters" for writing the font has no
 *         glyphs for (Arabic, Chinese...), "Emoji" for pictures alone, and
 *         "" for a message that is empty or only spaces.
 * @param  raw: the message as received (NUL-terminated UTF-8, may be empty).
 */
const char *MediaPlaceholder(const char *raw);

/**
 * @brief  Recognises the wrist being turned to look at the watch, from the
 *         accelerometer (watch axes, +Z out of the face, gravity included;
 *         see Compass/FaceTilt.hpp).
 *
 *         The face has to be turned away first (more than ~55 deg from
 *         facing up), then come to face up (within ~40 deg) and stay there
 *         for kHoldMs. A watch that is already face up when watching starts,
 *         as on a desk, is not a glance: the arm has to move.
 *
 *         The IMU's own wrist-wakeup gesture (lift-to-wake) is tuned to fire
 *         on a deliberate raise only, and only while the Gesture setting is
 *         on; this one is used while a private notification waits.
 */
class GlanceDetector
{
public:
    static constexpr float kAwayNz = 0.57f;     ///< cos 55 deg
    static constexpr float kFaceNz = 0.77f;     ///< cos 40 deg
    static constexpr uint32_t kHoldMs = 250;
    /// Readings far from 1 g are the arm moving, not a pose.
    static constexpr float kMinG = 6.0f;        ///< m/s^2
    static constexpr float kMaxG = 14.0f;

    void reset();
    /**
     * @param  x, y, z: one reading, m/s^2.
     * @param  tMs: its time, ms.
     * @return true once, on the reading that completes a glance.
     */
    bool feed(float x, float y, float z, uint32_t tMs);

    /// The face has been up and steady for kHoldMs, armed or not: someone
    /// is (or may be) reading. Used to keep a notification open.
    bool facing() const { return mFacing; }

private:
    bool mFacing = false;
    bool mFaceHolding = false;
    uint32_t mFaceStart = 0;
    bool mArmed = false;
    bool mFired = false;
    bool mHolding = false;
    uint32_t mHoldStart = 0;
};

// ---------------------------------------------------------------------------
// Alert styles (Settings > Notifications)
// ---------------------------------------------------------------------------

/// Vibration styles, softest first. Stored in WatchSettingsLocal::NotifAlerts.
enum VibStyle : uint8_t {
    VIB_OFF = 0, VIB_SOFT, VIB_TAP, VIB_STANDARD, VIB_STRONG, VIB_PULSE,
    VIB_HEARTBEAT, VIB_COUNT
};
/// Sound styles (the buzzer: beeps only, there is no speaker).
enum SndStyle : uint8_t {
    SND_OFF = 0, SND_BEEP, SND_DOUBLE, SND_RISING, SND_ALERT, SND_COUNT
};
static_assert(VIB_COUNT == WatchSettingsLocal::NotifAlerts::kVibStyles, "vib styles");
static_assert(SND_COUNT == WatchSettingsLocal::NotifAlerts::kSndStyles, "snd styles");
static_assert(VIB_STANDARD == WatchSettingsLocal::NotifAlerts::kVibStandard, "standard");
static_assert(SND_ALERT == WatchSettingsLocal::NotifAlerts::kSndAlert, "alert");

/// Menu name of a style ("Soft", "Heartbeat"...). ASCII.
const char *VibName(uint8_t style);
const char *SndName(uint8_t style);

/**
 * @brief  The haptic sequence of a vibration style.
 * @return Notes written to out (0 for Off), at most IVibro::skMaxNotes.
 */
uint8_t VibNotes(uint8_t style, Interface::IVibro::Note *out);

/**
 * @brief  The buzzer melody of a sound style at a level (1..3).
 * @return Notes written to out (0 for Off), at most IBuzzer::skMaxNotes.
 */
uint8_t SndNotes(uint8_t style, uint8_t level, Interface::IBuzzer::Note *out);

/// Which setting applies to a notification category.
WatchSettingsLocal::NotifAlerts::Kind KindOf(PhoneNotification::Category c);

/// Keeps the old single switches (Settings > Vibration/Sounds > Msg. & Calls)
/// in step with the styles: on while any kind alerts.
void SyncSwitches(WatchSettingsLocal &s);

} // namespace NotifApps

#endif // __NOTIFICATION_APPS_HPP
