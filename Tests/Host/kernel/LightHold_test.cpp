/**
 * @file LightHold_test.cpp
 * @brief Which backlight requests restart the off-timer.
 *
 * The backlight has one timer and many askers. What matters is that a short
 * request never ends a longer light early (a notification lit for 10 s stays
 * lit when the wrist gesture asks for 5), that a longer or later one still
 * extends it, that nothing is held back once the light is off, and that all
 * of it survives the tick counter wrapping.
 */

#include <gtest/gtest.h>

#include "External/LightHold.hpp"

#include <cstdint>

namespace {

TEST(LightHold, FirstRequestStartsTheTimer)
{
    LightHold hold;
    EXPECT_TRUE(hold.request(1000, 5000, false));
}

TEST(LightHold, AShorterRequestDoesNotCutALongerLight)
{
    LightHold hold;
    ASSERT_TRUE(hold.request(0, 10000, false));     // notification: until 10000
    EXPECT_FALSE(hold.request(2000, 5000, true));   // wrist: would end at 7000
    EXPECT_FALSE(hold.request(4999, 5000, true));   // would end at 9999
}

TEST(LightHold, ARequestThatEndsLaterExtends)
{
    LightHold hold;
    ASSERT_TRUE(hold.request(0, 10000, false));
    EXPECT_TRUE(hold.request(6000, 5000, true));    // ends at 11000
    // ...and that is now what a shorter one is measured against
    EXPECT_FALSE(hold.request(7000, 3000, true));
    EXPECT_TRUE(hold.request(7000, 5000, true));
}

TEST(LightHold, TheSameEndRestarts)
{
    // Equal is not "longer": restarting costs nothing and keeps the timer
    // and the record in step.
    LightHold hold;
    ASSERT_TRUE(hold.request(0, 10000, false));
    EXPECT_TRUE(hold.request(5000, 5000, true));
}

TEST(LightHold, NothingIsHeldOnceTheLightIsOff)
{
    // The timer ran out, or off() stopped it: the old end means nothing.
    LightHold hold;
    ASSERT_TRUE(hold.request(0, 20000, false));
    EXPECT_TRUE(hold.request(1000, 750, false));
    // and the short light that followed is the new measure
    EXPECT_TRUE(hold.request(1100, 5000, true));
}

TEST(LightHold, RepeatedRequestsKeepALongLightAlive)
{
    // An incoming call asks again every 2 s for as long as it rings.
    LightHold hold;
    ASSERT_TRUE(hold.request(0, 10000, false));
    for (uint32_t t = 2000; t <= 20000; t += 2000) {
        EXPECT_TRUE(hold.request(t, 10000, true)) << "t=" << t;
    }
}

TEST(LightHold, SurvivesTheCounterWrap)
{
    LightHold hold;
    const uint32_t nearEnd = UINT32_MAX - 2000;

    // A light that ends after the wrap...
    ASSERT_TRUE(hold.request(nearEnd, 10000, false));   // ends at 7999 (wrapped)
    // ...is not cut by a shorter request before the wrap,
    EXPECT_FALSE(hold.request(nearEnd + 1000, 5000, true));
    // nor by one after it,
    EXPECT_FALSE(hold.request(1000, 5000, true));
    // and is extended by one that ends later.
    EXPECT_TRUE(hold.request(4000, 5000, true));
}

} // namespace
