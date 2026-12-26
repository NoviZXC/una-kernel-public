#include <gtest/gtest.h>

#include <vector>

#include "DailyHealth/MotionDay.hpp"

using DailyHealth::MotionDay;

namespace
{
constexpr uint32_t kDay1 = 20261206;
constexpr uint32_t kDay2 = 20261207;
}

TEST(MotionDay, EncodeRoundsClampsAndMarksUnworn)
{
    EXPECT_EQ(MotionDay::encode(0, true), 0);
    EXPECT_EQ(MotionDay::encode(499, true), 0);
    EXPECT_EQ(MotionDay::encode(500, true), 1);
    EXPECT_EQ(MotionDay::encode(3400, true), 3);
    EXPECT_EQ(MotionDay::encode(60000, true), 60);
    EXPECT_EQ(MotionDay::encode(90000, true), 60);   // late tick: clamp
    EXPECT_EQ(MotionDay::encode(5000, false), MotionDay::kUnworn);
}

TEST(MotionDay, FirstTickSeedsThenBooksThePreviousMinute)
{
    MotionDay d;
    EXPECT_EQ(d.onMinute(kDay1, 600, 1000, true), MotionDay::Tick::Seeded);
    EXPECT_EQ(d.cells()[599], MotionDay::kNoData);           // partly before boot
    EXPECT_EQ(d.onMinute(kDay1, 601, 8000, true), MotionDay::Tick::Booked);
    EXPECT_EQ(d.cells()[600], 7);                             // 7 s in 10:00
    EXPECT_EQ(d.onMinute(kDay1, 602, 8000, false), MotionDay::Tick::Booked);
    EXPECT_EQ(d.cells()[601], MotionDay::kUnworn);
    EXPECT_EQ(d.cells()[602], MotionDay::kNoData);            // not reached yet
    EXPECT_TRUE(d.dirty());
}

TEST(MotionDay, MidnightClosesTheLastMinuteOfTheOldDay)
{
    MotionDay d;
    d.onMinute(kDay1, 1438, 0, true);
    d.onMinute(kDay1, 1439, 2000, true);                       // 23:58 = 2 s
    EXPECT_EQ(d.onMinute(kDay2, 0, 5000, true), MotionDay::Tick::Rolled);
    EXPECT_EQ(d.finishedDateKey(), kDay1);
    EXPECT_EQ(d.finished()[1438], 2);
    EXPECT_EQ(d.finished()[1439], 3);                          // 23:59 = 3 s
    EXPECT_EQ(d.dateKey(), kDay2);
    EXPECT_EQ(d.cells()[0], MotionDay::kNoData);
    d.onMinute(kDay2, 1, 5000, true);
    EXPECT_EQ(d.cells()[0], 0);
}

TEST(MotionDay, RestoreAfterRebootKeepsEarlierMinutes)
{
    std::vector<uint8_t> saved(MotionDay::kMinutes, MotionDay::kNoData);
    saved[100] = 12;
    MotionDay d;
    ASSERT_TRUE(d.restore(kDay1, saved.data(), saved.size()));
    EXPECT_FALSE(d.dirty());
    EXPECT_EQ(d.onMinute(kDay1, 200, 50000, true), MotionDay::Tick::Seeded);
    d.onMinute(kDay1, 201, 50000, true);
    EXPECT_EQ(d.cells()[100], 12);
    EXPECT_EQ(d.cells()[200], 0);
    EXPECT_FALSE(d.restore(kDay1, saved.data(), 10));          // wrong size resets
    EXPECT_EQ(d.cells()[100], MotionDay::kNoData);
}

TEST(MotionDay, RebootIntoANewDayRollsTheRestoredOne)
{
    std::vector<uint8_t> saved(MotionDay::kMinutes, 0);
    MotionDay d;
    d.restore(kDay1, saved.data(), saved.size());
    EXPECT_EQ(d.onMinute(kDay2, 30, 0, true), MotionDay::Tick::Rolled);
    EXPECT_EQ(d.finishedDateKey(), kDay1);
    EXPECT_EQ(d.dateKey(), kDay2);
}

TEST(MotionDay, SummarizeAddsMotionAndCountsUnworn)
{
    MotionDay d;
    d.onMinute(kDay1, 10, 0, true);
    d.onMinute(kDay1, 11, 4000, true);    // m10 = 4
    d.onMinute(kDay1, 12, 4000, false);   // m11 = unworn
    d.onMinute(kDay1, 13, 10000, true);   // m12 = 6
    uint16_t sec = 0, unworn = 0;
    d.summarize(10, 20, sec, unworn);
    EXPECT_EQ(sec, 10);
    EXPECT_EQ(unworn, 1);
}
