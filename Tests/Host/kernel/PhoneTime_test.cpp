// The phone's time with a zone picked on the watch: converted with the phone's
// own offset, whichever order its time and its zone arrive in.

#include "Time/PhoneTime.hpp"

#include <gtest/gtest.h>

#include "PosixTimeZone.hpp"  // The host tests' rule reader
#include "Time/CivilTime.hpp"
#include "Time/TimeZoneTable.hpp"

namespace {

std::tm civil(int y, int mon, int d, int h, int min = 0, int s = 0)
{
    std::tm t{};
    t.tm_year = y - 1900;
    t.tm_mon = mon - 1;
    t.tm_mday = d;
    t.tm_hour = h;
    t.tm_min = min;
    t.tm_sec = s;
    return t;
}

int64_t utc(int y, int mon, int d, int h, int min = 0, int s = 0)
{
    return CivilTime::toSeconds(civil(y, mon, d, h, min, s));
}

constexpr int kHour = 3600;
constexpr int kLondonSummer = 1 * kHour;    // BST
constexpr int kNewYorkSummer = -4 * kHour;  // EDT

// Local time on the face with Sydney picked.
std::tm sydneyFace(int64_t at)
{
    const TimeZoneTable::Zone *zone = TimeZoneTable::get(TimeZoneTable::find("Australia/Sydney"));
    PosixTimeZone::Rule rule{};
    EXPECT_TRUE(zone != nullptr && PosixTimeZone::parse(zone->rule, rule));
    return CivilTime::fromSeconds(at + PosixTimeZone::offsetAt(rule, at));
}

}  // namespace

// A notification's timestamp is the phone's local time. Its age does not
// depend on the zone the watch shows, only on the phone's offset.
TEST(PhoneTime, AgeOfAPhoneTimestamp)
{
    const int64_t now = utc(2027, 7, 15, 12);

    EXPECT_EQ(PhoneTime::age(civil(2027, 7, 15, 12, 59, 55), kLondonSummer, now), 5);
    EXPECT_EQ(PhoneTime::age(civil(2027, 7, 15, 12, 10), kLondonSummer, now), 50 * 60);
    EXPECT_EQ(PhoneTime::age(civil(2027, 7, 15, 7, 59, 55), kNewYorkSummer, now), 5);
    // The phone's clock a little ahead of the watch's.
    EXPECT_EQ(PhoneTime::age(civil(2027, 7, 15, 13, 0, 3), kLondonSummer, now), -3);
    // The phone's date is not UTC's.
    EXPECT_EQ(PhoneTime::age(civil(2027, 7, 14, 23, 30), kNewYorkSummer, utc(2027, 7, 15, 3, 31)), 60);
}

TEST(CivilTime, RoundTripsSecondsAndDates)
{
    for (int64_t s : {INT64_C(0), INT64_C(-1), INT64_C(951782400) /* 2000-02-29 */, INT64_C(1815652800),
                      INT64_C(4102444799) /* 2099-12-31 23:59:59 */, INT64_C(-2208988800) /* 1900-01-01 */}) {
        EXPECT_EQ(CivilTime::toSeconds(CivilTime::fromSeconds(s)), s);
    }
}

TEST(CivilTime, KnowsTheDate)
{
    const std::tm t = CivilTime::fromSeconds(utc(2027, 3, 14, 7, 30, 15));
    EXPECT_EQ(t.tm_year, 127);
    EXPECT_EQ(t.tm_mon, 2);
    EXPECT_EQ(t.tm_mday, 14);
    EXPECT_EQ(t.tm_hour, 7);
    EXPECT_EQ(t.tm_min, 30);
    EXPECT_EQ(t.tm_sec, 15);
    EXPECT_EQ(t.tm_wday, 0);  // Sunday
    EXPECT_EQ(t.tm_yday, 72);
    EXPECT_EQ(CivilTime::toSeconds(civil(2026, 12, 31, 23, 59, 60)), utc(2027, 1, 1, 0));
}

// The phone in London sends 13:00 BST with Sydney picked: the clock gets
// 12:00 UTC, and the face shows Sydney's 22:00.
TEST(PhoneTime, PhoneTimeIsConvertedWithThePhonesOffset)
{
    const int64_t clock = PhoneTime::localToUtc(civil(2027, 7, 15, 13), kLondonSummer);
    EXPECT_EQ(clock, utc(2027, 7, 15, 12));

    const std::tm face = sydneyFace(clock);
    EXPECT_EQ(face.tm_hour, 22);
    EXPECT_EQ(face.tm_mday, 15);
}

// The app writes its time, then its zone. Arriving in New York from London,
// its 08:00 is first read with London's offset, then put right by the zone.
TEST(PhoneTime, TimeFirstThenZone)
{
    int64_t clock = PhoneTime::localToUtc(civil(2027, 7, 15, 8), kLondonSummer);
    EXPECT_EQ(clock, utc(2027, 7, 15, 7));  // Five hours early until the zone arrives

    clock = PhoneTime::afterOffsetChange(clock, kLondonSummer, kNewYorkSummer);
    EXPECT_EQ(clock, utc(2027, 7, 15, 12));
    EXPECT_EQ(sydneyFace(clock).tm_hour, 22);
}

// The zone first, then the time: the clock is right again once the time arrives.
TEST(PhoneTime, ZoneFirstThenTime)
{
    int64_t clock = utc(2027, 7, 15, 12);

    clock = PhoneTime::afterOffsetChange(clock, kLondonSummer, kNewYorkSummer);
    EXPECT_EQ(clock, utc(2027, 7, 15, 17));  // Five hours late until the time arrives

    clock = PhoneTime::localToUtc(civil(2027, 7, 15, 8), kNewYorkSummer);
    EXPECT_EQ(clock, utc(2027, 7, 15, 12));
    EXPECT_EQ(sydneyFace(clock).tm_hour, 22);
}

// The registers of a watch no phone has set read as zone 0 and DST -1. That is
// no offset, not one a second behind.
TEST(PhoneTime, UnsetDstIsNoOffset)
{
    EXPECT_EQ(PhoneTime::utcOffset(0, -1), 0);
    EXPECT_EQ(PhoneTime::utcOffset(0, 0), 0);
    EXPECT_EQ(PhoneTime::utcOffset(0, kHour), kLondonSummer);
    EXPECT_EQ(PhoneTime::utcOffset(-5 * kHour, kHour), kNewYorkSummer);
}

// The same offset again leaves the clock; a change that is only DST (London
// into BST) moves it like any other, keeping the phone's local time.
TEST(PhoneTime, OnlyAChangedOffsetMovesTheClock)
{
    EXPECT_EQ(PhoneTime::afterOffsetChange(utc(2027, 7, 15, 12), kLondonSummer, kLondonSummer), utc(2027, 7, 15, 12));
    EXPECT_EQ(PhoneTime::afterOffsetChange(utc(2027, 7, 15, 12), 0, kLondonSummer), utc(2027, 7, 15, 11));
}
