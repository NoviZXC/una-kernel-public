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
 *         U+FE0F, the zero-width joiner U+200D and the pictographic blocks
 *         U+2600..U+27BF. Malformed sequences are dropped too.
 *         Runs of spaces left behind collapse to one, and the result is
 *         trimmed.
 * @param  in: NUL-terminated UTF-8.
 * @param  out: destination buffer.
 * @param  outLen: size of out, including the terminating NUL.
 * @return Bytes written, excluding the NUL.
 */
size_t SanitizeUtf8(const char *in, char *out, size_t outLen);

} // namespace NotifApps

#endif // __NOTIFICATION_APPS_HPP
