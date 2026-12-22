/**
 ******************************************************************************
 * @file    GlanceSelect.hpp
 * @brief   What the Glances screen shows for each glance app, and when
 ******************************************************************************
 */

#ifndef APP_GLANCE_SELECT_HPP
#define APP_GLANCE_SELECT_HPP

#include <cstdint>

namespace App {

/// Where a glance's entry in a list comes from.
enum class GlanceSource {
    kLive,          ///< what the running app last sent
    kCached,        ///< what it showed on the last visit
    kPlaceholder,   ///< its name only: nothing to show yet, or ever on this visit
    kOmit,          ///< not in the list at all
};

/// An app's first update is usually its placeholder ("---"), its second the
/// first real value, about 100 ms later. Over a cached value the first one is
/// held back until the second arrives or this long after the glance started,
/// so a real number is not swapped for "---" and back again. A first update
/// that is already real waits no longer than that.
constexpr uint32_t kGlanceHoldFirstUpdateMs = 500;

struct GlanceInputs {
    bool requested = false;        ///< asked to start its glance on this visit
    bool alive = false;            ///< instance there, service running or a request pending
                                   ///< (not read here: a stopped app keeps its row)
    bool glanceRunning = false;    ///< in glance mode now
    uint32_t updates = 0;          ///< updates sent since its glance started
    bool hasData = false;          ///< what it sent has at least one control
    uint32_t msSinceStart = 0;     ///< since its glance started
    bool hasCache = false;         ///< values kept from an earlier visit
};

/**
 * @brief   Decide what one glance app contributes to a list.
 * @details
 *  - Live once it has sent something, except that its first update waits up
 *    to kGlanceHoldFirstUpdateMs behind a cached value.
 *  - Otherwise its cached values, or its name alone if it has never shown
 *    any: while it starts, so the list has its full length from the start and
 *    nothing is inserted into it later; and if it stops without sending (the
 *    kernel refused to start it, for one, when every image slot was taken),
 *    so its row keeps the values it showed last time instead of vanishing.
 *  - Left out only if it was not asked on this visit.
 */
inline GlanceSource SelectGlance(const GlanceInputs &in)
{
    if (!in.requested) {
        return GlanceSource::kOmit;
    }

    if (in.glanceRunning && in.updates > 0 && in.hasData) {
        if (in.hasCache && in.updates == 1 && in.msSinceStart < kGlanceHoldFirstUpdateMs) {
            return GlanceSource::kCached;
        }
        return GlanceSource::kLive;
    }

    return in.hasCache ? GlanceSource::kCached : GlanceSource::kPlaceholder;
}

/**
 * @brief   Decide what one installed glance app contributes to a list sent
 *          while the Glances screen is closed (at boot, after the USB drive).
 * @details No app is running then, so every installed one is listed: with
 *          what it showed last time if there was a last time, else by name
 *          alone. The GUI keeps the list and draws it on the frame the screen
 *          opens, so even the first visit after boot opens with every row.
 */
inline GlanceSource SelectGlanceAtRest(bool hasCache)
{
    return hasCache ? GlanceSource::kCached : GlanceSource::kPlaceholder;
}

} // namespace App

#endif // APP_GLANCE_SELECT_HPP
