/**
 ******************************************************************************
 * @file    NotificationVibration_test.cpp
 * @brief   Notification vibration strength levels.
 ******************************************************************************
 */

#include <gtest/gtest.h>

#include "NotificationVibration.hpp"
#include "WatchSettingsLocal.hpp"

namespace NV = NotificationVibration;
using V = Interface::IVibro;

TEST(NotificationVibration, DefaultIsTheOriginalVibration)
{
    V::Note notes[V::skMaxNotes];
    uint8_t gain = 0;
    ASSERT_EQ(NV::pattern(NV::kDefaultLevel, notes, gain), 1);
    EXPECT_EQ(notes[0].effect, V::ALERT_1000MS_100);
    EXPECT_EQ(notes[0].loop, 0);
    EXPECT_EQ(gain, 100);
}

TEST(NotificationVibration, LowerLevelsPlayTheirStep)
{
    for (uint8_t level = NV::kMinLevel; level < NV::kMaxLevel; ++level) {
        const NV::Step& step = NV::kSteps[level - NV::kMinLevel];
        V::Note notes[V::skMaxNotes];
        uint8_t gain = 0;
        ASSERT_EQ(NV::pattern(level, notes, gain), 1) << "level " << int(level);
        EXPECT_EQ(gain, step.gain);
        EXPECT_EQ(notes[0].effect, step.effect);
        EXPECT_EQ(notes[0].loop, 0);             // a single buzz
        EXPECT_EQ(notes[0].pause, 0u);
    }
}

TEST(NotificationVibration, StepsGetStrongerAndUseRealGains)
{
    for (uint8_t i = 0; i < NV::kMaxLevel - 1; ++i) {
        const NV::Step& s = NV::kSteps[i];
        EXPECT_TRUE(s.gain == 100 || s.gain == 75 || s.gain == 50 || s.gain == 25)
                << "step " << int(i);
        EXPECT_GE(s.effect, 1);
        EXPECT_LE(s.effect, 127);
        if (i > 0) {
            EXPECT_GT(s.percent, NV::kSteps[i - 1].percent) << "step " << int(i);
        }
    }
}

TEST(NotificationVibration, UnusedNotesAreCleared)
{
    V::Note notes[V::skMaxNotes];
    for (auto& n : notes) {
        n.effect = 99;
        n.loop = 2;
        n.pause = 500;
    }
    uint8_t gain = 0;
    const uint8_t used = NV::pattern(2, notes, gain);
    for (uint8_t i = used; i < V::skMaxNotes; ++i) {
        EXPECT_EQ(notes[i].effect, 0);
        EXPECT_EQ(notes[i].pause, 0u);
    }
}

TEST(NotificationVibration, OutOfRangeLevelsMeanTheDefault)
{
    EXPECT_EQ(NV::sanitize(0), NV::kDefaultLevel);
    EXPECT_EQ(NV::sanitize(6), NV::kDefaultLevel);
    EXPECT_EQ(NV::sanitize(-1), NV::kDefaultLevel);
    EXPECT_EQ(NV::sanitize(255), NV::kDefaultLevel);
    EXPECT_EQ(NV::sanitize(257), NV::kDefaultLevel);   // not narrowed to 1 first
    EXPECT_EQ(NV::sanitize(3), 3);

    V::Note notes[V::skMaxNotes];
    uint8_t gain = 0;
    ASSERT_EQ(NV::pattern(0, notes, gain), 1);
    EXPECT_EQ(notes[0].effect, V::ALERT_1000MS_100);
}

TEST(NotificationVibration, StepsThroughTheLevelsAndWraps)
{
    EXPECT_EQ(NV::next(1), 2);
    EXPECT_EQ(NV::next(4), 5);
    EXPECT_EQ(NV::next(5), 1);
    EXPECT_EQ(NV::next(0), 1);   // out of range: the default (5), then 1
}

TEST(NotificationVibration, ReadsAStoredLevelAsWritten)
{
    for (char c = '1'; c <= '5'; ++c) {
        const char text[] = {c, '\0'};
        EXPECT_EQ(NV::fromStoredText(text), c - '0') << text;
    }
}

TEST(NotificationVibration, AnyOtherStoredTextMeansTheDefault)
{
    // Valid JSON numbers a number parser would read as 1 from their first
    // digit, out-of-range levels, and values that are not plain numbers.
    for (const char* text : {"1e2", "1.5", "1E0", "10", "257", "0", "6", "-1",
                             "01", "true", "null", ""}) {
        EXPECT_EQ(NV::fromStoredText(text), NV::kDefaultLevel) << text;
    }
}

TEST(NotificationVibration, SettingsStartAtTheDefaultAndCompareTheLevel)
{
    WatchSettingsLocal a;
    WatchSettingsLocal b;
    EXPECT_EQ(a.vibro.level, NV::kDefaultLevel);

    // A change of strength alone has to count as a change, or it is not saved.
    b.vibro.level = 3;
    EXPECT_NE(a.vibro, b.vibro);
    EXPECT_NE(a, b);
}
