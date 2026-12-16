/**
 * Host unit tests for App::GlanceRetryGate and App::ForNearestWanted -- when
 * a glance the kernel refused (no image slot) is asked to start again.
 *
 * After a restart the resident services hold image slots, the eleventh glance
 * is refused, and two of the residents exit about ten seconds later. These
 * tests pin the rules for asking the refused glance again: only after a slot
 * is released, at most one retry per release, never more than the slots free
 * or the glances waiting, a release nobody could use dropped rather than
 * saved, and the nearest glance first.
 */

#include <cstddef>
#include <cstdint>
#include <vector>

#include <gtest/gtest.h>

#include "App/GlanceRetry.hpp"

namespace {

using App::GlanceRetryGate;

GlanceRetryGate Started(uint32_t releases)
{
    GlanceRetryGate g;
    g.start(releases);
    return g;
}

TEST(GlanceRetry, NothingWithoutARelease)
{
    GlanceRetryGate g = Started(7);
    EXPECT_EQ(g.take(7, 3, 2), 0u);
    EXPECT_EQ(g.take(7, 3, 2), 0u);
}

// Back to Start exits: one slot back, one glance asked again.
TEST(GlanceRetry, OneRetryPerRelease)
{
    GlanceRetryGate g = Started(7);
    EXPECT_EQ(g.take(8, 1, 1), 1u);
    // The same release does not count twice.
    EXPECT_EQ(g.take(8, 1, 1), 0u);
}

// Back to Start and Alarm both exit before anyone looks: two releases, but
// only one refused glance, so one retry.
TEST(GlanceRetry, NoMoreThanTheGlancesWaiting)
{
    GlanceRetryGate g = Started(0);
    EXPECT_EQ(g.take(2, 2, 1), 1u);
}

// Two releases, but a resident took one slot back before the Backend looked:
// one retry, not two that are bound to be refused.
TEST(GlanceRetry, NoMoreThanTheSlotsFree)
{
    GlanceRetryGate g = Started(0);
    EXPECT_EQ(g.take(2, 1, 3), 1u);
    EXPECT_EQ(g.take(2, 0, 3), 0u);
}

// A release while nothing was waiting is gone: a glance refused later is not
// asked again on its account (no storm from old releases).
TEST(GlanceRetry, AReleaseNobodyCouldUseIsDropped)
{
    GlanceRetryGate g = Started(0);
    EXPECT_EQ(g.take(3, 3, 0), 0u);
    EXPECT_EQ(g.take(3, 3, 1), 0u);
    EXPECT_EQ(g.take(4, 3, 1), 1u);
}

// A retry that is refused again releases nothing, so it earns nothing.
TEST(GlanceRetry, ARefusedRetryCannotRetryItself)
{
    GlanceRetryGate g = Started(0);
    EXPECT_EQ(g.take(1, 1, 1), 1u);
    for (int tick = 0; tick < 10; ++tick) {
        EXPECT_EQ(g.take(1, 0, 1), 0u);
    }
}

// Releases before the screen opened do not count on this visit.
TEST(GlanceRetry, StartForgetsEarlierReleases)
{
    GlanceRetryGate g = Started(0);
    g.start(50);
    EXPECT_EQ(g.take(50, 4, 4), 0u);
    EXPECT_EQ(g.take(51, 4, 4), 1u);
}

TEST(GlanceRetry, TheReleaseCountMayWrap)
{
    GlanceRetryGate g = Started(UINT32_MAX);
    EXPECT_EQ(g.take(1, 5, 5), 2u);    // UINT32_MAX -> 0 -> 1: two releases
}

// The per-visit limit is the Manager's (it counts tries per glance); here,
// that it is small enough to rule out a loop and big enough for two exits.
TEST(GlanceRetry, PerVisitLimit)
{
    EXPECT_GE(App::kGlanceRetriesPerVisit, 2);
    EXPECT_LE(App::kGlanceRetriesPerVisit, 5);
}

std::vector<size_t> Picked(size_t n, size_t at, size_t max, std::vector<bool> refused)
{
    std::vector<size_t> out;
    App::ForNearestWanted(n, at, max,
        [&](size_t i) { return refused[i]; },
        [&](size_t i) { out.push_back(i); });
    return out;
}

// Refused: glances 5 (row 6) and 9 (row 10). Opened on Notifications (row 0):
// row 10 is two away round the ring, row 6 is six, so 9 first.
TEST(GlanceRetry, NearestRefusedFirst)
{
    std::vector<bool> refused(11, false);
    refused[5] = true;
    refused[9] = true;
    EXPECT_EQ(Picked(11, 0, 1, refused), (std::vector<size_t>{9}));
    EXPECT_EQ(Picked(11, 0, 5, refused), (std::vector<size_t>{9, 5}));
    // Opened on glance 4 (row 5): row 6 is next to it.
    EXPECT_EQ(Picked(11, 5, 1, refused), (std::vector<size_t>{5}));
}

TEST(GlanceRetry, NothingPickedWhenNoneRefused)
{
    EXPECT_TRUE(Picked(11, 3, 4, std::vector<bool>(11, false)).empty());
    EXPECT_TRUE(Picked(0, 0, 4, {}).empty());
}

} // namespace
