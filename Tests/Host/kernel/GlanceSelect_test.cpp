/**
 * Host unit tests for App::SelectGlance -- what the Glances screen shows for
 * each glance app while the apps start.
 *
 * The rule exists to keep two promises at once. The list has its full length
 * from the first frame, so nothing is inserted into it as the apps report and
 * the wheel does not jump. And a real value, once shown, is not swapped for a
 * placeholder and back: an app's first update is usually "---", so over a
 * cached value it waits for the second. The tests pin down both, that an app
 * which stops without sending keeps its row, and that only an app not asked
 * on this visit drops out of the list.
 */

#include <cstdint>

#include <gtest/gtest.h>

#include "App/GlanceSelect.hpp"

namespace {

using App::GlanceInputs;
using App::GlanceSource;
using App::SelectGlance;
using App::SelectGlanceAtRest;
using App::kGlanceHoldFirstUpdateMs;

GlanceInputs Starting(bool cached)
{
    GlanceInputs in;
    in.requested = true;
    in.alive = true;
    in.hasCache = cached;
    return in;
}

GlanceInputs Reported(uint32_t updates, uint32_t msSinceStart, bool cached)
{
    GlanceInputs in = Starting(cached);
    in.glanceRunning = true;
    in.updates = updates;
    in.hasData = true;
    in.msSinceStart = msSinceStart;
    return in;
}

// The first visit after boot: the app's name, so its row is there from the
// first list and the list does not grow as the apps report.
TEST(GlanceSelect, StartingWithNothingCachedIsAPlaceholder)
{
    EXPECT_EQ(SelectGlance(Starting(false)), GlanceSource::kPlaceholder);
}

TEST(GlanceSelect, StartingWithACacheShowsTheCache)
{
    EXPECT_EQ(SelectGlance(Starting(true)), GlanceSource::kCached);

    // Running, but nothing sent yet on this visit.
    GlanceInputs in = Starting(true);
    in.glanceRunning = true;
    EXPECT_EQ(SelectGlance(in), GlanceSource::kCached);
}

TEST(GlanceSelect, FirstUpdateWithNothingCachedIsShownAtOnce)
{
    EXPECT_EQ(SelectGlance(Reported(1, 30, false)), GlanceSource::kLive);
}

// The first update is usually the placeholder: over a cached value it waits.
TEST(GlanceSelect, FirstUpdateIsHeldBehindTheCache)
{
    EXPECT_EQ(SelectGlance(Reported(1, 30, true)), GlanceSource::kCached);
    EXPECT_EQ(SelectGlance(Reported(1, kGlanceHoldFirstUpdateMs - 1, true)), GlanceSource::kCached);
}

TEST(GlanceSelect, SecondUpdateEndsTheHold)
{
    EXPECT_EQ(SelectGlance(Reported(2, 130, true)), GlanceSource::kLive);
}

// An app whose real value is slow (a heart rate still settling) shows what it
// has once the hold runs out, rather than the old value for ever.
TEST(GlanceSelect, HoldExpires)
{
    EXPECT_EQ(SelectGlance(Reported(1, kGlanceHoldFirstUpdateMs, true)), GlanceSource::kLive);
}

TEST(GlanceSelect, AnEmptyUpdateIsNotLive)
{
    GlanceInputs in = Reported(2, 200, false);
    in.hasData = false;
    EXPECT_EQ(SelectGlance(in), GlanceSource::kPlaceholder);
}

// Refused (every image slot taken) or exited before sending: the row stays,
// with what it showed last time, so the list does not shrink and the wheel
// does not jump. With nothing cached, its name alone.
TEST(GlanceSelect, StoppedBeforeReportingKeepsItsLastValues)
{
    GlanceInputs in = Starting(true);
    in.alive = false;
    EXPECT_EQ(SelectGlance(in), GlanceSource::kCached);
    in.hasCache = false;
    EXPECT_EQ(SelectGlance(in), GlanceSource::kPlaceholder);
}

// Sent, then stopped: what it sent went live and became its cache, and that
// is what the row keeps.
TEST(GlanceSelect, StoppedAfterReportingKeepsItsLastValues)
{
    GlanceInputs in = Reported(2, 300, true);
    in.alive = false;
    in.glanceRunning = false;
    EXPECT_EQ(SelectGlance(in), GlanceSource::kCached);
}

// The list a refused app leaves is the one it would have made starting: the
// same rows, so a refusal moves nothing on screen.
TEST(GlanceSelect, StoppedMatchesStarting)
{
    for (bool cached : {false, true}) {
        GlanceInputs stopped = Starting(cached);
        stopped.alive = false;
        EXPECT_EQ(SelectGlance(stopped), SelectGlance(Starting(cached)));
    }
}

TEST(GlanceSelect, NotAskedOnThisVisitIsLeftOut)
{
    GlanceInputs in = Reported(3, 900, true);
    in.requested = false;
    EXPECT_EQ(SelectGlance(in), GlanceSource::kOmit);
}

// Sent while the screen is closed: every installed glance is listed, so the
// first visit after boot has every row on its first frame.
TEST(GlanceSelect, AtRestEveryGlanceIsListed)
{
    EXPECT_EQ(SelectGlanceAtRest(false), GlanceSource::kPlaceholder);
    EXPECT_EQ(SelectGlanceAtRest(true), GlanceSource::kCached);
}

// The row a placeholder makes at rest is the one the open path makes for a
// starting app with nothing cached, so the first list of a visit matches the
// one the GUI kept and nothing moves.
TEST(GlanceSelect, AtRestMatchesAStartingApp)
{
    EXPECT_EQ(SelectGlanceAtRest(false), SelectGlance(Starting(false)));
    EXPECT_EQ(SelectGlanceAtRest(true), SelectGlance(Starting(true)));
}

} // namespace
