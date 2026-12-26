#include <gtest/gtest.h>

#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "DailyHealth/SleepTracker.hpp"

using namespace DailyHealth::Sleep;

namespace
{
/// Axis minute of a clock time on the night axis (18:00 -> 14:00).
uint16_t ax(int h, int m) { return static_cast<uint16_t>(axisOf(h * 60 + m, h >= 18)); }

/// A night: busy until bed, quiet (a twitch now and then) in bed, busy after.
std::vector<uint8_t> night(uint16_t bed, uint16_t up, uint16_t n = kSpan)
{
    std::vector<uint8_t> c(n, 0);
    for (uint16_t i = 0; i < n; ++i) {
        if (i < bed || i >= up) c[i] = (i % 3 == 0) ? 0 : 40;
        else c[i] = (i % 47 == 0) ? 4 : 0;
    }
    return c;
}

uint8_t hrFlat(void* ctx, uint16_t axis)
{
    const auto* v = static_cast<const std::vector<uint8_t>*>(ctx);
    return (*v)[axis];
}

Record rec(uint32_t key, uint16_t asleep, float rmssd, float hr)
{
    Record r{};
    r.dateKey = key;
    r.asleepMin = asleep;
    r.lnRmssdX1000 = rmssd > 0 ? static_cast<int16_t>(std::lround(std::log(rmssd) * 1000)) : kNone;
    r.nightHrX10 = static_cast<uint16_t>(std::lround(hr * 10));
    r.score = kNoScore;
    return r;
}
} // namespace

TEST(SleepTracker, AxisMapsEveningAndMorning)
{
    EXPECT_EQ(axisOf(18 * 60, true), 0);
    EXPECT_EQ(axisOf(23 * 60 + 59, true), 359);
    EXPECT_EQ(axisOf(17 * 60, true), -1);
    EXPECT_EQ(axisOf(0, false), 360);
    EXPECT_EQ(axisOf(13 * 60 + 59, false), kSpan - 1);
    EXPECT_EQ(axisOf(14 * 60, false), -1);
    EXPECT_EQ(minuteOfDayOf(0), 18 * 60);
    EXPECT_EQ(minuteOfDayOf(360), 0);
}

TEST(SleepTracker, FindsOnsetAndWakeOfAQuietNight)
{
    const auto c = night(ax(23, 10), ax(7, 0));
    Night nt{};
    analyzeNight(c.data(), static_cast<uint16_t>(c.size()), nt);
    ASSERT_TRUE(nt.found);
    EXPECT_NEAR(nt.onset, ax(23, 10), 10);
    EXPECT_NEAR(nt.wake, ax(7, 0), 10);
    EXPECT_GT(nt.asleepMin, 7 * 60);
    EXPECT_EQ(nt.wakeups, 0);
}

TEST(SleepTracker, NoBlockWhenAlwaysBusy)
{
    std::vector<uint8_t> c(kSpan, 30);
    Night nt{};
    analyzeNight(c.data(), kSpan, nt);
    EXPECT_FALSE(nt.found);
}

TEST(SleepTracker, MissingDataDoesNotSplitTheNightButUnwornDoes)
{
    auto c = night(ax(23, 0), ax(7, 0));
    // 75 min with no data in the middle (reboot, USB drive open).
    for (uint16_t i = ax(2, 0); i < ax(3, 15); ++i) c[i] = kNoData;
    Night nt{};
    analyzeNight(c.data(), kSpan, nt);
    ASSERT_TRUE(nt.found);
    EXPECT_NEAR(nt.wake, ax(7, 0), 10);
    EXPECT_NEAR(nt.onset, ax(23, 0), 10);

    // The same gap marked unworn: the longest block wins (03:15-07:00).
    for (uint16_t i = ax(1, 0); i < ax(3, 15); ++i) c[i] = kUnworn;
    analyzeNight(c.data(), kSpan, nt);
    ASSERT_TRUE(nt.found);
    EXPECT_NEAR(nt.onset, ax(3, 15), 10);
}

TEST(SleepTracker, CountsWakeupsOfFiveMinutesOrMore)
{
    auto c = night(ax(23, 0), ax(7, 0));
    for (uint16_t i = ax(3, 0); i < ax(3, 8); ++i) c[i] = 45;   // up for 8 min
    Night nt{};
    analyzeNight(c.data(), kSpan, nt);
    ASSERT_TRUE(nt.found);
    EXPECT_GE(nt.wakeups, 1);
    EXPECT_GE(nt.awakeMin, 5);
}

TEST(SleepTracker, ReportsOnlyOnceUpAndAbout)
{
    const uint16_t wake = ax(7, 0);
    auto c = night(ax(23, 0), wake);
    // Analyse as the watch does: only the minutes booked so far.
    auto at = [&](uint16_t now) {
        Night nt{};
        analyzeNight(c.data(), now, nt);
        return std::make_pair(nt, isUp(c.data(), now, nt));
    };
    EXPECT_FALSE(at(wake + 5).second);     // just got up
    EXPECT_TRUE(at(wake + 20).second);     // up and moving for 20 min
    // Awake but lying still (light fidgeting): motion alone reads it as sleep
    // (the known limit of actigraphy), so no report until the person moves.
    auto still = night(ax(23, 0), wake);
    for (uint16_t i = wake; i < kSpan; ++i) still[i] = (i % 2 == 0) ? 5 : 0;
    Night nt{};
    analyzeNight(still.data(), wake + 25, nt);
    ASSERT_TRUE(nt.found);
    EXPECT_FALSE(isUp(still.data(), wake + 25, nt));
    analyzeNight(still.data(), wake + 120, nt);
    EXPECT_GT(nt.wake, wake + 60);
    EXPECT_FALSE(isUp(still.data(), wake + 120, nt));
}

TEST(SleepTracker, ShortRestIsNotANight)
{
    auto c = night(ax(23, 0), ax(1, 0));   // 2 h
    Night nt{};
    analyzeNight(c.data(), ax(3, 0), nt);
    ASSERT_TRUE(nt.found);
    EXPECT_FALSE(isUp(c.data(), ax(3, 0), nt));
}

TEST(SleepTracker, NightHrvUsesTheFirstFourHoursAndValidWindows)
{
    Night nt{};
    nt.found = true; nt.onset = 300; nt.wake = 800;
    std::vector<Window> w = {
        {310, 500, 95}, {330, 600, 90}, {350, 700, 99},   // 50, 60, 70 ms in the first 4 h
        {360, 3000, 60},                                  // poor window: ignored
        {700, 1200, 95},                                  // after 4 h
        {200, 900, 99},                                   // before onset
    };
    float ln = 0; uint8_t used = 0; bool f4 = false;
    ASSERT_TRUE(nightHrv(w.data(), w.size(), nt, ln, used, f4));
    EXPECT_TRUE(f4);
    EXPECT_EQ(used, 3);
    EXPECT_NEAR(std::exp(ln), 60.0, 0.01);

    // Too few early: falls back to the whole night (60, 70, 120 -> 70).
    w[0].keptPct = 50;
    ASSERT_TRUE(nightHrv(w.data(), w.size(), nt, ln, used, f4));
    EXPECT_FALSE(f4);
    EXPECT_NEAR(std::exp(ln), 70.0, 0.01);

    w[1].keptPct = 50;
    EXPECT_FALSE(nightHrv(w.data(), w.size(), nt, ln, used, f4));
}

TEST(SleepTracker, NightHeartRateIsTheLowestHalfHour)
{
    std::vector<uint8_t> hr(kSpan, 0);
    for (uint16_t i = 300; i < 800; i += 5) hr[i] = 60;
    for (uint16_t i = 500; i < 540; i += 5) hr[i] = 50;
    Night nt{};
    nt.found = true; nt.onset = 300; nt.wake = 800;
    EXPECT_EQ(nightHeartRateX10(hrFlat, &hr, nt), 500);
    std::vector<uint8_t> none(kSpan, 0);
    EXPECT_EQ(nightHeartRateX10(hrFlat, &none, nt), 0);
}

TEST(SleepTracker, DaysBetweenCrossesMonthsAndYears)
{
    EXPECT_EQ(daysBetween(20261231, 20270101), 1);
    EXPECT_EQ(daysBetween(20260228, 20260301), 1);
    EXPECT_EQ(daysBetween(20280228, 20280301), 2);
    EXPECT_EQ(daysBetween(20261210, 20261201), -9);
}

TEST(SleepTracker, HistoryKeepsDateOrderReplacesAndRoundTrips)
{
    History h;
    h.upsert(rec(20261205, 400, 60, 52));
    h.upsert(rec(20261203, 420, 62, 51));
    h.upsert(rec(20261204, 410, 61, 50));
    h.upsert(rec(20261204, 300, 40, 55));   // same night again: replaced
    ASSERT_EQ(h.count(), 3u);
    EXPECT_EQ(h.at(0).dateKey, 20261203u);
    EXPECT_EQ(h.at(1).asleepMin, 300);
    uint8_t buf[kHistBytes];
    const size_t n = h.serialize(buf, sizeof(buf));
    EXPECT_EQ(n, 8 + 3 * sizeof(Record));
    History g;
    ASSERT_TRUE(g.deserialize(buf, n));
    EXPECT_EQ(g.count(), 3u);
    EXPECT_EQ(std::memcmp(&g.at(2), &h.at(2), sizeof(Record)), 0);
    buf[0] = 'X';
    EXPECT_FALSE(g.deserialize(buf, n));
    EXPECT_EQ(g.count(), 0u);

    History full;
    for (uint32_t d = 0; d < kHistMax + 5; ++d) full.upsert(rec(20261001 + d, 400, 60, 50));
    EXPECT_EQ(full.count(), kHistMax);
    EXPECT_EQ(full.at(0).dateKey, 20261006u);
}

TEST(SleepTracker, RecoveryNeedsThreeNightsOfBaseline)
{
    History h;
    h.upsert(rec(20261208, 470, 60, 52));
    h.upsert(rec(20261209, 470, 60, 52));
    const Recovery r = score(h, rec(20261210, 480, 60, 52));
    EXPECT_EQ(r.score, kNoScore);
    EXPECT_EQ(r.baseNights, 2);
    EXPECT_STREQ(label(r.score), "learning");
}

TEST(SleepTracker, RecoveryOnAnOrdinaryAndOnALowNight)
{
    History h;
    const float base[] = {58, 62, 60, 59, 61, 60};
    for (int i = 0; i < 6; ++i) h.upsert(rec(20261204 + i, 480, base[i], 52));
    const Recovery ok = score(h, rec(20261210, 480, 60, 52));
    EXPECT_NEAR(ok.hrvScore, 75, 3);
    EXPECT_EQ(ok.hrScore, 80);
    EXPECT_EQ(ok.sleepScore, 100);
    EXPECT_FALSE(ok.hrvLow);
    EXPECT_GE(ok.score, 75);
    EXPECT_STREQ(label(ok.score), "ready to push");

    const Recovery low = score(h, rec(20261210, 300, 40, 58));
    EXPECT_TRUE(low.hrvLow);
    EXPECT_LE(low.hrvScore, 45);
    EXPECT_EQ(low.hrScore, 44);              // 80 - 6 * 6 bpm
    EXPECT_LT(low.score, 50);                // a low-HRV night caps the total
    EXPECT_STREQ(label(low.score), "take it easy");
    EXPECT_LT(low.hrvDeltaPct, -25);
}

TEST(SleepTracker, ReportTextFitsAndReadsWell)
{
    Night nt{};
    nt.found = true; nt.onset = ax(0, 32); nt.wake = ax(8, 30);
    nt.asleepMin = 468; nt.awakeMin = 10; nt.wakeups = 1;
    History h;
    h.upsert(rec(20261208, 470, 80, 52));
    h.upsert(rec(20261209, 470, 82, 52));
    Record t = rec(20261210, 468, 89, 51);
    const Recovery r = score(h, t);
    char title[32], sub[24], body[200];
    formatReport(nt, t, r, title, sizeof(title), sub, sizeof(sub), body, sizeof(body));
    EXPECT_STREQ(title, "Sleep 7h 48m");
    EXPECT_STREQ(sub, "00:32 - 08:30");
    const std::string b(body);
    EXPECT_NE(b.find("HRV 89 ms"), std::string::npos);
    EXPECT_NE(b.find("Night HR 51 bpm"), std::string::npos);
    EXPECT_NE(b.find("Recovery: learning (2 of 3 nights)"), std::string::npos);
    EXPECT_NE(b.find("Experimental estimate"), std::string::npos);
    for (char ch : b) EXPECT_TRUE(ch == '\n' || (ch >= 32 && ch < 127));
}

TEST(SleepTracker, ShortUnwornDropoutsDoNotEndTheNight)
{
    auto c = night(ax(23, 0), ax(7, 0));
    for (uint16_t i = ax(4, 48); i < ax(5, 0); ++i) c[i] = kUnworn;   // 12 min drop-out
    for (uint16_t i = ax(6, 37); i < ax(6, 46); ++i) c[i] = kUnworn;  // 9 min drop-out
    Night nt{};
    analyzeNight(c.data(), kSpan, nt);
    ASSERT_TRUE(nt.found);
    EXPECT_NEAR(nt.onset, ax(23, 0), 10);
    EXPECT_NEAR(nt.wake, ax(7, 0), 10);
}

TEST(SleepTracker, StillAndAwakeThenWatchOffStartsTheNightAfter)
{
    // Night 15->16: still in bed 23:30-00:20, moving 00:20-00:40, watch off
    // 00:40-01:05 (taken off), asleep from about 01:20.
    auto c = night(ax(23, 30), ax(8, 0));
    for (uint16_t i = ax(0, 20); i < ax(0, 40); ++i) c[i] = (i % 2) ? 12 : 0;
    for (uint16_t i = ax(0, 40); i < ax(1, 5); ++i) c[i] = kUnworn;
    Night nt{};
    analyzeNight(c.data(), kSpan, nt);
    ASSERT_TRUE(nt.found);
    EXPECT_GE(nt.onset, ax(1, 5));
    EXPECT_NEAR(nt.wake, ax(8, 0), 10);
}

TEST(SleepTracker, WatchOffAfterHoursAsleepKeepsTheNight)
{
    // Night 12->13: unworn runs of 20 and 28 min after three hours asleep.
    auto c = night(ax(0, 0), ax(9, 15));
    for (uint16_t i = ax(3, 45); i < ax(4, 5); ++i) c[i] = kUnworn;
    for (uint16_t i = ax(6, 31); i < ax(6, 59); ++i) c[i] = kUnworn;
    Night nt{};
    analyzeNight(c.data(), kSpan, nt);
    ASSERT_TRUE(nt.found);
    EXPECT_NEAR(nt.onset, ax(0, 0), 10);
    EXPECT_NEAR(nt.wake, ax(9, 15), 10);
}

TEST(SleepTracker, ShortTimeOffTheWristAfterMotionIsAWakeup)
{
    // Night 14->15: got up at 23:50 (48 s, 15 s) and took the watch off 7 min.
    auto c = night(ax(22, 0), ax(6, 40));
    Night calm{};
    for (uint16_t i = ax(23, 54); i < ax(0, 1); ++i) c[i] = kUnworn;
    analyzeNight(c.data(), kSpan, calm);       // a drop-out while still
    c[ax(23, 50)] = 48;
    c[ax(23, 51)] = 15;
    Night nt{};
    analyzeNight(c.data(), kSpan, nt);
    ASSERT_TRUE(calm.found);
    ASSERT_TRUE(nt.found);
    EXPECT_EQ(nt.wakeups, calm.wakeups + 1);
    EXPECT_GE(nt.awakeMin, calm.awakeMin + 7);
    EXPECT_NEAR(nt.onset, ax(22, 0), 10);
}

TEST(SleepTracker, TossingInBedIsNotGettingUp)
{
    auto c = night(ax(23, 0), ax(8, 30));
    // 06:40-07:20: restless, a few seconds to half a minute now and then.
    const uint8_t toss[] = {0, 17, 14, 0, 12, 0, 0, 8, 4, 0, 6, 0, 39, 29, 2, 0, 8, 2, 0, 3};
    for (uint16_t k = 0; k < 40; ++k) c[ax(6, 40) + k] = toss[k % 20];
    for (uint16_t now = ax(6, 45); now < ax(8, 30); now += 5) {
        Night nt{};
        analyzeNight(c.data(), now, nt);
        EXPECT_FALSE(isUp(c.data(), now, nt)) << "reported at axis " << now;
    }
    Night nt{};
    analyzeNight(c.data(), ax(8, 50), nt);
    EXPECT_TRUE(isUp(c.data(), ax(8, 50), nt));
}

TEST(SleepTracker, BandMarksAsleepAwakeAndUnwornSlices)
{
    auto c = night(ax(23, 0), ax(7, 0));
    // 20 min up in the middle of the night, 15 min off the wrist later
    for (uint16_t i = ax(2, 0); i < ax(2, 20); ++i) c[i] = 50;
    for (uint16_t i = ax(4, 0); i < ax(4, 15); ++i) c[i] = kUnworn;
    std::vector<uint8_t> bits(kSpan / 8, 0);
    Night n{};
    analyzeNight(c.data(), kSpan, n, bits.data());
    ASSERT_TRUE(n.found);
    uint8_t band[kBandBins];
    buildBand(c.data(), kSpan, n, bits.data(), band);
    auto binOf = [&](uint16_t a) { return (a - n.onset) * kBandBins / (n.wake - n.onset); };
    EXPECT_EQ(bandState(band[0]), kBandAsleep);
    EXPECT_EQ(bandState(band[binOf(ax(2, 10))]), kBandAwake);
    EXPECT_GE(bandMotion(band[binOf(ax(2, 10))]), 40);
    EXPECT_EQ(bandState(band[binOf(ax(4, 5))]), kBandUnworn);
    EXPECT_EQ(bandState(band[kBandBins - 1]), kBandAsleep);
    EXPECT_LE(bandMotion(band[0]), 2);
}

TEST(SleepTracker, HeartRateSlicesAndTheirLowestHalfHour)
{
    std::vector<uint8_t> hr(kSpan, 0);
    Night n{};
    n.found = true;
    n.onset = ax(0, 0);
    n.wake = ax(8, 0);
    for (uint16_t i = n.onset; i < n.wake; i += 5) hr[i] = 60;
    for (uint16_t i = ax(4, 0); i < ax(4, 30); i += 5) hr[i] = 48;   // 04:00-04:30
    uint16_t low = 0;
    EXPECT_EQ(nightHeartRateX10(hrFlat, &hr, n, &low), 480u);
    EXPECT_EQ(low, ax(3, 56));   // first window holding only the six 48s
    uint8_t bins[kHrBins];
    const uint8_t lb = buildHrBins(hrFlat, &hr, n, low, bins);
    EXPECT_EQ(lb, 12);              // 04:15 is half way through 00:00-08:00
    EXPECT_EQ(bins[0], 60);
    EXPECT_LT(bins[12], 60);
    EXPECT_EQ(buildHrBins(hrFlat, &hr, n, 0xFFFF, bins), kNoBin);
}

TEST(SleepTracker, WeekdayOfDateKeys)
{
    EXPECT_EQ(weekdayOf(20261210u), 4);   // Thursday
    EXPECT_EQ(weekdayOf(20261213u), 0);   // Sunday
    EXPECT_EQ(weekdayOf(20270101u), 5);   // Friday
}
