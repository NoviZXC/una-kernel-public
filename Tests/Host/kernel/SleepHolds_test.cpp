#include <gtest/gtest.h>

#include "SleepMode/SleepHolds.hpp"

namespace {

using SleepMode::Holds;

TEST(SleepHolds, StartsEmpty)
{
    Holds h;
    EXPECT_FALSE(h.any());
    EXPECT_EQ(h.count(), 0u);
}

TEST(SleepHolds, OneHoldPerApp)
{
    Holds h;
    EXPECT_TRUE(h.add(0xA1));
    EXPECT_TRUE(h.add(0xA1));           // again: still one hold
    EXPECT_EQ(h.count(), 1u);
    EXPECT_TRUE(h.add(0xB2));
    EXPECT_EQ(h.count(), 2u);
}

TEST(SleepHolds, ReleaseOnlyTheAppsOwn)
{
    Holds h;
    h.add(0xA1);
    h.add(0xB2);
    EXPECT_FALSE(h.remove(0xC3));       // never held
    EXPECT_TRUE(h.remove(0xA1));
    EXPECT_FALSE(h.contains(0xA1));
    EXPECT_TRUE(h.contains(0xB2));
    EXPECT_FALSE(h.remove(0xA1));       // released twice
    EXPECT_EQ(h.count(), 1u);
}

TEST(SleepHolds, FullTableRefuses)
{
    Holds h;
    for (uint64_t id = 1; id <= Holds::kMax; ++id) {
        EXPECT_TRUE(h.add(id));
    }
    EXPECT_FALSE(h.add(0xFF));
    EXPECT_TRUE(h.add(1));              // a holder asking again is fine
    EXPECT_EQ(h.count(), Holds::kMax);
}

TEST(SleepHolds, StoppedAppsLoseTheirHolds)
{
    Holds h;
    h.add(1);
    h.add(2);
    h.add(3);
    const uint8_t released = h.releaseStopped([](uint64_t id) { return id == 2; });
    EXPECT_EQ(released, 2u);
    EXPECT_EQ(h.count(), 1u);
    EXPECT_TRUE(h.contains(2));
}

} // namespace
