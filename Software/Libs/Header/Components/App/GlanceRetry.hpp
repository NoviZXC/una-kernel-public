/**
 ******************************************************************************
 * @file    GlanceRetry.hpp
 * @brief   When to ask a refused glance to start again
 ******************************************************************************
 *
 * The kernel has a fixed number of image slots. With the watch face and the
 * resident services holding some of them, a glance started late in a visit
 * can be refused ("no slot"). Some residents exit a few seconds after boot and
 * free their slots, and a refused glance can then start after all, on the
 * same visit. These are the rules for asking it again, kept apart from the
 * Backend so they can be tested on the host:
 *
 *  - only after a slot has been released, at most one retry per release;
 *  - never more than the slots free now, or than the glances waiting;
 *  - nearest the glance the screen opened on first;
 *  - each glance at most kGlanceRetriesPerVisit times per visit, so a glance
 *    that loads and then fails (giving its slot back) cannot loop.
 *
 ******************************************************************************
 */

#ifndef APP_GLANCE_RETRY_HPP
#define APP_GLANCE_RETRY_HPP

#include <cstddef>
#include <cstdint>

#include "Shared/GlanceListOrder.hpp"

namespace App {

/// How many times one refused glance is asked again on one visit.
constexpr uint8_t kGlanceRetriesPerVisit = 3;

/**
 * @brief   Turns image slot releases into a number of retries.
 * @details Counts releases from App::ImageHeap::releases(), a running total
 *          that may wrap. Each release allows one retry; a release with no
 *          refused glance waiting, or no slot free by the time it is looked
 *          at, is dropped rather than saved, so an old release never starts
 *          anything later. A retry that is refused again releases nothing
 *          (it never got a slot), so it cannot earn itself another.
 */
class GlanceRetryGate {
public:
    /// From now on: releases before @p releases do not count. On open.
    void start(uint32_t releases)
    {
        mSeen = releases;
    }

    /**
     * @brief   How many refused glances to ask again now.
     * @param   releases: ImageHeap::releases() now.
     * @param   freeSlots: image slots free now.
     * @param   waiting: refused glances that may still be asked again.
     */
    uint32_t take(uint32_t releases, uint32_t freeSlots, uint32_t waiting)
    {
        const uint32_t freed = releases - mSeen;    // wraps correctly
        mSeen = releases;
        uint32_t n = freed;
        if (freeSlots < n) {
            n = freeSlots;
        }
        if (waiting < n) {
            n = waiting;
        }
        return n;
    }

private:
    uint32_t mSeen = 0;
};

/**
 * @brief   Visit up to @p max glances for which @p wanted(i) holds, nearest
 *          row @p at first, as App::GlanceListOrder::ForEachNearestFirst
 *          orders them.
 * @retval  How many were visited.
 */
template <class Wanted, class Visit>
size_t ForNearestWanted(size_t n, size_t at, size_t max, Wanted wanted, Visit visit)
{
    size_t done = 0;
    GlanceListOrder::ForEachNearestFirst(n, at, [&](size_t i) {
        if (done < max && wanted(i)) {
            visit(i);
            ++done;
        }
    });
    return done;
}

} // namespace App

#endif // APP_GLANCE_RETRY_HPP
