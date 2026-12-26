/**
 * @file RrStats_test.cpp
 * @brief Overnight HRV: cleaning optical R-R intervals, reducing a window
 *        to RMSSD, and booking windows into the day's record.
 */

#include <gtest/gtest.h>

#include "DailyHealth/DailyLedger.hpp"
#include "DailyHealth/HealthCalculator.hpp"
#include "Hrv/RrStats.hpp"

#include <cmath>
#include <ctime>
#include <vector>

using Hrv::HrvWindow;
using Hrv::RrWindowStats;
using Hrv::computeRrStats;
using Hrv::nightRmssdX10;

namespace {

/// Alternating long/short beats: every successive difference is 2*amp,
/// so RMSSD is exactly 2*amp and SDNN is amp.
std::vector<float> alternating(size_t n, float mean, float amp)
{
    std::vector<float> v(n);
    for (size_t i = 0; i < n; ++i) {
        v[i] = mean + ((i % 2u) ? amp : -amp);
    }
    return v;
}

std::tm tmAt(int year, int mon, int mday, int hour, int min)
{
    std::tm t{};
    t.tm_year = year - 1900;
    t.tm_mon  = mon - 1;
    t.tm_mday = mday;
    t.tm_hour = hour;
    t.tm_min  = min;
    return t;
}

HrvWindow win(uint16_t minute, uint16_t rmssdX10)
{
    HrvWindow w{};
    w.minuteOfDay = minute;
    w.rmssdX10    = rmssdX10;
    w.meanRrMs    = 1000;
    w.keptPct     = 100;
    return w;
}

} // namespace

TEST(RrStats, CleanAlternatingSeriesGivesExactRmssdAndSdnn)
{
    const auto rr = alternating(120, 1000.0f, 20.0f);
    const RrWindowStats s = computeRrStats(rr.data(), rr.size());

    EXPECT_TRUE(s.valid);
    EXPECT_EQ(s.beats, 120);
    EXPECT_EQ(s.kept, 120);
    EXPECT_EQ(s.keptPct, 100);
    EXPECT_EQ(s.meanRrMs, 1000);
    EXPECT_EQ(s.rmssdX10, 400);  // 40.0 ms
    EXPECT_EQ(s.sdnnX10, 200);   // 20.0 ms
}

TEST(RrStats, MissedBeatIsRejectedAndDoesNotCreateAFakeDifference)
{
    auto rr = alternating(120, 1000.0f, 20.0f);
    rr[60] = 2000.0f;  // a missed beat: two intervals merged into one
    const RrWindowStats s = computeRrStats(rr.data(), rr.size());

    EXPECT_TRUE(s.valid);
    EXPECT_EQ(s.kept, 119);
    // Without the rejection the 1000 ms jump would dominate RMSSD.
    EXPECT_EQ(s.rmssdX10, 400);
}

TEST(RrStats, ImplausibleIntervalsAreRejected)
{
    std::vector<float> rr = alternating(100, 900.0f, 10.0f);
    rr[10] = 150.0f;           // 400 bpm
    rr[20] = 2500.0f;          // 24 bpm
    rr[30] = std::nanf("");
    const RrWindowStats s = computeRrStats(rr.data(), rr.size());

    EXPECT_EQ(s.kept, 97);
    EXPECT_EQ(s.rmssdX10, 200);
}

TEST(RrStats, NoisyWindowIsReportedInvalid)
{
    // Every other interval is an artefact: too few clean pairs.
    std::vector<float> rr(100);
    for (size_t i = 0; i < rr.size(); ++i) {
        rr[i] = (i % 2u) ? 1000.0f : 450.0f;
    }
    const RrWindowStats s = computeRrStats(rr.data(), rr.size());

    EXPECT_FALSE(s.valid);
    EXPECT_LT(s.keptPct, 60);
}

// Test build 8: a window is valid from 80 % of its intervals accepted.
TEST(RrStats, WindowBelowEightyPercentKeptIsInvalid)
{
    // 78 clean beats, then 22 out of range: plenty of pairs, 78 % kept.
    std::vector<float> rr = alternating(100, 900.0f, 10.0f);
    for (size_t i = 78; i < rr.size(); ++i) { rr[i] = 150.0f; }
    const RrWindowStats s = computeRrStats(rr.data(), rr.size());

    EXPECT_EQ(s.keptPct, 78);
    EXPECT_FALSE(s.valid);
    EXPECT_EQ(s.rmssdX10, 200);   // still computed, for the trace
}

TEST(RrStats, WindowAtEightyPercentKeptIsValid)
{
    std::vector<float> rr = alternating(100, 900.0f, 10.0f);
    for (size_t i = 80; i < rr.size(); ++i) { rr[i] = 150.0f; }
    const RrWindowStats s = computeRrStats(rr.data(), rr.size());

    EXPECT_EQ(s.keptPct, 80);
    EXPECT_TRUE(s.valid);
}

/// Rest, a short arousal, then rest at a slower rhythm: the shape of a real
/// overnight window. The reference follows accepted beats only, so without
/// the re-anchor every beat after the arousal is rejected.
std::vector<float> restArousalRest()
{
    std::vector<float> v;
    for (int i = 0; i < 40; ++i) { v.push_back(1100.0f + ((i % 2) ? 20.0f : -20.0f)); }
    for (int i = 0; i < 12; ++i) { v.push_back(800.0f + ((i % 2) ? 10.0f : -10.0f)); }
    for (int i = 0; i < 80; ++i) { v.push_back(1400.0f + ((i % 2) ? 25.0f : -25.0f)); }
    return v;
}

TEST(RrStats, ReferenceFollowsARealChangeOfRhythm)
{
    const std::vector<float> rr = restArousalRest();
    const RrWindowStats s = computeRrStats(rr.data(), rr.size());

    // Only the 8 beats that prove each new rhythm are given up (twice).
    EXPECT_EQ(s.kept, rr.size() - 16u);
    EXPECT_TRUE(s.valid);
}

TEST(RrStats, WithoutReanchorTheWindowIsLostAfterAnArousal)
{
    const std::vector<float> rr = restArousalRest();
    Hrv::RrFilterConfig cfg;
    cfg.relockBeats = 0;
    const RrWindowStats s = computeRrStats(rr.data(), rr.size(), cfg);

    EXPECT_EQ(s.kept, 40u);           // nothing after the arousal
    EXPECT_FALSE(s.valid);
}

TEST(RrStats, ScatteredArtefactsDoNotMoveTheReference)
{
    // A missed beat (double interval) every 6th beat for a while: rejected
    // intervals never agree 8 in a row, so the reference stays put and the
    // clean beats in between are all kept.
    std::vector<float> rr;
    for (int i = 0; i < 120; ++i) {
        rr.push_back((i % 6 == 5) ? 1900.0f : 1000.0f + ((i % 2) ? 15.0f : -15.0f));
    }
    const RrWindowStats s = computeRrStats(rr.data(), rr.size());
    EXPECT_EQ(s.kept, 100u);
    EXPECT_TRUE(s.valid);
}

TEST(RrStats, ARunOfRejectedBeatsThatDisagreeDoesNotReanchor)
{
    // After clean rest, wild intervals (in range, but all over the place).
    std::vector<float> rr;
    for (int i = 0; i < 40; ++i) { rr.push_back(1000.0f); }
    const float wild[] = {450, 1700, 620, 1500, 480, 1900, 700, 1650, 520, 1800, 610, 1450};
    for (int k = 0; k < 5; ++k) { for (float w : wild) { rr.push_back(w); } }
    const RrWindowStats s = computeRrStats(rr.data(), rr.size());
    EXPECT_EQ(s.kept, 40u);
    EXPECT_FALSE(s.valid);
}

TEST(RrStats, ShortWindowIsInvalidButStillMeasured)
{
    const auto rr = alternating(20, 1000.0f, 15.0f);
    const RrWindowStats s = computeRrStats(rr.data(), rr.size());

    EXPECT_FALSE(s.valid);           // 19 pairs < 30
    EXPECT_EQ(s.rmssdX10, 300);
}

TEST(RrStats, EmptyInputIsInvalid)
{
    const RrWindowStats s = computeRrStats(nullptr, 0);
    EXPECT_FALSE(s.valid);
    EXPECT_EQ(s.beats, 0);
    EXPECT_EQ(s.rmssdX10, 0);
}

TEST(NightRmssd, MedianOfValidWindowsInRange)
{
    const HrvWindow w[] = {
        win(23 * 60, 900),   // previous evening: outside [00:00, 12:00)
        win(1 * 60, 420),
        win(2 * 60, 0),      // invalid window
        win(3 * 60, 380),
        win(4 * 60, 2000),   // spoiled by movement; the median ignores it
        win(13 * 60, 100),   // afternoon: outside the range
    };
    EXPECT_EQ(nightRmssdX10(w, 6, 0, 12 * 60), 420);
}

TEST(NightRmssd, EvenCountAveragesTheMiddleTwo)
{
    const HrvWindow w[] = { win(60, 400), win(120, 500) };
    EXPECT_EQ(nightRmssdX10(w, 2, 0, 720), 450);
}

TEST(NightRmssd, FewerThanTwoWindowsGivesZero)
{
    const HrvWindow w[] = { win(60, 400), win(120, 0) };
    EXPECT_EQ(nightRmssdX10(w, 2, 0, 720), 0);
    EXPECT_EQ(nightRmssdX10(nullptr, 0, 0, 720), 0);
}

TEST(DailyLedgerHrv, FinishedWindowIsBookedToTheMinuteItWasSeen)
{
    DailyHealth::DailyLedger l;
    l.startDay(DailyHealth::DailyDate::fromTm(tmAt(2026, 12, 5, 0, 0)));

    DailyHealth::DailyLedger::Snapshot s{};
    l.onMinuteTick(tmAt(2026, 12, 5, 2, 0), s);
    EXPECT_EQ(l.metrics().hrvWindowCount, 0);

    s.hrvWindows = 1;
    s.lastHrv    = win(0, 455);
    l.clearDirty();
    l.onMinuteTick(tmAt(2026, 12, 5, 2, 31), s);

    ASSERT_EQ(l.metrics().hrvWindowCount, 1);
    EXPECT_EQ(l.metrics().hrvWindows[0].minuteOfDay, 2 * 60 + 31);
    EXPECT_EQ(l.metrics().hrvWindows[0].rmssdX10, 455);
    EXPECT_TRUE(l.dirty());

    // The same count on the next tick books nothing new.
    l.onMinuteTick(tmAt(2026, 12, 5, 2, 32), s);
    EXPECT_EQ(l.metrics().hrvWindowCount, 1);
}

TEST(DailyLedgerHrv, NightValueReachesTheRecord)
{
    DailyHealth::DailyLedger l;
    l.startDay(DailyHealth::DailyDate::fromTm(tmAt(2026, 12, 5, 0, 0)));

    DailyHealth::DailyLedger::Snapshot s{};
    const uint16_t values[] = { 400, 450, 500 };
    for (int i = 0; i < 3; ++i) {
        s.hrvWindows = static_cast<uint32_t>(i + 1);
        s.lastHrv    = win(0, values[i]);
        l.onMinuteTick(tmAt(2026, 12, 5, 1 + i, 0), s);
    }

    const DailyHealth::DailyRecord r = l.composeRecord(tmAt(2026, 12, 5, 8, 0));
    EXPECT_EQ(r.nightHrvRmssdX10, 450);
}

TEST(DailyLedgerHrv, WindowsStopAtTheDailyCap)
{
    DailyHealth::DailyLedger l;
    l.startDay(DailyHealth::DailyDate::fromTm(tmAt(2026, 12, 5, 0, 0)));

    DailyHealth::DailyLedger::Snapshot s{};
    for (int i = 0; i < 100; ++i) {
        s.hrvWindows = static_cast<uint32_t>(i + 1);
        s.lastHrv    = win(0, 400);
        l.onMinuteTick(tmAt(2026, 12, 5, i / 6, (i % 6) * 10), s);
    }
    EXPECT_EQ(l.metrics().hrvWindowCount, DailyHealth::DailyMetrics::kMaxHrvWindows);
}

TEST(DailyLedgerHrv, ResetReanchorsTheWindowCount)
{
    DailyHealth::DailyLedger l;
    DailyHealth::DailyLedger::Snapshot s{};
    s.hrvWindows = 7;
    l.resetTo(DailyHealth::DailyDate::fromTm(tmAt(2026, 12, 5, 0, 0)), s);

    l.onMinuteTick(tmAt(2026, 12, 5, 3, 0), s);
    EXPECT_EQ(l.metrics().hrvWindowCount, 0);
}
