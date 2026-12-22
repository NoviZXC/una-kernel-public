// The zones offered in Settings > Clock > Time Zone: looking them up, storing
// them by name, and the UTC offset each one's POSIX rule gives.

#include "Time/TimeZoneTable.hpp"

#include <gtest/gtest.h>

#include <cstring>
#include <string>

#include "PosixTimeZone.hpp"  // The host tests' rule reader
#include "Time/CivilTime.hpp"

namespace {

int64_t utc(int y, int mon, int d, int h, int min = 0, int s = 0)
{
    std::tm t{};
    t.tm_year = y - 1900;
    t.tm_mon = mon - 1;
    t.tm_mday = d;
    t.tm_hour = h;
    t.tm_min = min;
    t.tm_sec = s;
    return CivilTime::toSeconds(t);
}

PosixTimeZone::Rule ruleOf(const char *name)
{
    const TimeZoneTable::Zone *zone = TimeZoneTable::get(TimeZoneTable::find(name));
    EXPECT_NE(zone, nullptr) << name;
    PosixTimeZone::Rule rule{};
    if (zone != nullptr) {
        EXPECT_TRUE(PosixTimeZone::parse(zone->rule, rule)) << zone->rule;
    }
    return rule;
}

int32_t offset(const char *name, int64_t at) { return PosixTimeZone::offsetAt(ruleOf(name), at); }

constexpr int32_t kHour = 3600;

}  // namespace

// --- Lookup and storage -----------------------------------------------------

TEST(TimeZoneTable, FindsAZoneByName)
{
    const int16_t i = TimeZoneTable::find("Europe/London");
    const TimeZoneTable::Zone *zone = TimeZoneTable::get(i);
    ASSERT_NE(zone, nullptr);
    EXPECT_STREQ(zone->name, "Europe/London");
    EXPECT_STREQ(zone->label, "London");
    EXPECT_STREQ(TimeZoneTable::kRegions[zone->region].label, "Europe");
}

TEST(TimeZoneTable, EmptyOrUnknownNameIsAuto)
{
    EXPECT_EQ(TimeZoneTable::find(""), TimeZoneTable::kAuto);
    EXPECT_EQ(TimeZoneTable::find("Mars/Olympus_Mons"), TimeZoneTable::kAuto);
    EXPECT_EQ(TimeZoneTable::find("europe/london"), TimeZoneTable::kAuto);  // Names are exact
    EXPECT_EQ(TimeZoneTable::find("Europe/London "), TimeZoneTable::kAuto);
    EXPECT_EQ(TimeZoneTable::get(TimeZoneTable::kAuto), nullptr);
    EXPECT_EQ(TimeZoneTable::get(static_cast<int16_t>(TimeZoneTable::kZoneCount)), nullptr);
}

// What the settings file stores reads back as the same choice.
TEST(TimeZoneTable, SettingsRoundTrip)
{
    EXPECT_STREQ(TimeZoneTable::settingName(TimeZoneTable::kAuto), "");
    EXPECT_EQ(TimeZoneTable::find(TimeZoneTable::settingName(TimeZoneTable::kAuto)), TimeZoneTable::kAuto);

    for (int16_t i = 0; i < static_cast<int16_t>(TimeZoneTable::kZoneCount); ++i) {
        EXPECT_EQ(TimeZoneTable::find(TimeZoneTable::settingName(i)), i) << TimeZoneTable::kZones[i].name;
    }
}

// Each region is one run of entries, and fits the picker's 30-item wheel.
TEST(TimeZoneTable, RegionsCoverTheTableInOrder)
{
    ASSERT_LE(TimeZoneTable::kRegionCount + 1, 30);  // Plus "Auto"
    uint16_t next = 0;
    for (uint8_t r = 0; r < TimeZoneTable::kRegionCount; ++r) {
        const TimeZoneTable::Region &region = TimeZoneTable::kRegions[r];
        EXPECT_EQ(region.first, next) << region.label;
        EXPECT_GT(region.count, 0) << region.label;
        EXPECT_LE(region.count, 30) << region.label;
        for (uint16_t i = region.first; i < region.first + region.count; ++i) {
            EXPECT_EQ(TimeZoneTable::kZones[i].region, r) << TimeZoneTable::kZones[i].name;
        }
        next = static_cast<uint16_t>(region.first + region.count);
    }
    EXPECT_EQ(next, TimeZoneTable::kZoneCount);
}

// Whether a label fits the screen is a pixel question, which the generator
// checks against the watch's fonts; here, only that it fits the menu items'
// 32-character text buffers with the ending 0.
TEST(TimeZoneTable, LabelsAreShortAscii)
{
    for (uint16_t i = 0; i < TimeZoneTable::kZoneCount; ++i) {
        const char *label = TimeZoneTable::kZones[i].label;
        EXPECT_GT(std::strlen(label), 0u);
        EXPECT_LE(std::strlen(label), 31u) << label;
        for (const char *c = label; *c != '\0'; ++c) {
            EXPECT_TRUE(*c >= 0x20 && *c < 0x7F) << label;
        }
    }
}

// --- Rules ------------------------------------------------------------------

TEST(TimeZoneTable, EveryRuleFitsTheRoomKeptForIt)
{
    for (int16_t i = 0; i < static_cast<int16_t>(TimeZoneTable::kZoneCount); ++i) {
        EXPECT_LE(std::strlen(TimeZoneTable::kZones[i].rule), TimeZoneTable::kMaxRuleLength)
                << TimeZoneTable::kZones[i].name;
    }
}

TEST(TimeZoneTable, EveryRuleParses)
{
    for (uint16_t i = 0; i < TimeZoneTable::kZoneCount; ++i) {
        PosixTimeZone::Rule rule{};
        EXPECT_TRUE(PosixTimeZone::parse(TimeZoneTable::kZones[i].rule, rule))
            << TimeZoneTable::kZones[i].name << ": " << TimeZoneTable::kZones[i].rule;
        // The phone's Local Time Information carries DST as a positive amount.
        EXPECT_GE(rule.dstOffset, rule.stdOffset) << TimeZoneTable::kZones[i].name;
    }
}

// Every rule against the tz database at four instants of 2027.
TEST(TimeZoneTable, EveryRuleMatchesTheTzDatabase)
{
    struct Vector {
        const char *zone;
        int64_t at;
        int32_t offset;
    };
    static const Vector kVectors[] = {
#include "TimeZoneTable_vectors.inc"
    };

    ASSERT_EQ(sizeof(kVectors) / sizeof(kVectors[0]), TimeZoneTable::kZoneCount * 4u);
    for (const Vector &v : kVectors) {
        EXPECT_EQ(offset(v.zone, v.at), v.offset) << v.zone << " at " << v.at;
    }
}

TEST(PosixTimeZone, London)
{
    EXPECT_EQ(offset("Europe/London", utc(2027, 1, 15, 12)), 0);
    EXPECT_EQ(offset("Europe/London", utc(2027, 7, 15, 12)), 1 * kHour);
}

// Southern hemisphere: DST in January, and it ends on the first Sunday of
// April, 03:00 AEDT (16:00 UTC the day before).
TEST(PosixTimeZone, Sydney)
{
    EXPECT_EQ(offset("Australia/Sydney", utc(2027, 1, 15, 12)), 11 * kHour);
    EXPECT_EQ(offset("Australia/Sydney", utc(2027, 7, 15, 12)), 10 * kHour);
    EXPECT_EQ(offset("Australia/Sydney", utc(2027, 4, 3, 15, 59, 59)), 11 * kHour);
    EXPECT_EQ(offset("Australia/Sydney", utc(2027, 4, 3, 16)), 10 * kHour);
}

TEST(PosixTimeZone, KolkataAndKathmandu)
{
    for (int month : {1, 7}) {
        EXPECT_EQ(offset("Asia/Kolkata", utc(2027, month, 15, 12)), 5 * kHour + 30 * 60);
        EXPECT_EQ(offset("Asia/Kathmandu", utc(2027, month, 15, 12)), 5 * kHour + 45 * 60);
    }
}

// US Eastern: into DST on the second Sunday of March at 02:00 EST (07:00 UTC),
// out on the first Sunday of November at 02:00 EDT (06:00 UTC).
TEST(PosixTimeZone, NewYorkAcrossItsDstChanges)
{
    bool dst = true;
    const PosixTimeZone::Rule ny = ruleOf("America/New_York");

    EXPECT_EQ(PosixTimeZone::offsetAt(ny, utc(2027, 3, 14, 6, 59, 59), &dst), -5 * kHour);
    EXPECT_FALSE(dst);
    EXPECT_EQ(PosixTimeZone::offsetAt(ny, utc(2027, 3, 14, 7), &dst), -4 * kHour);
    EXPECT_TRUE(dst);
    EXPECT_EQ(PosixTimeZone::offsetAt(ny, utc(2027, 11, 7, 5, 59, 59), &dst), -4 * kHour);
    EXPECT_TRUE(dst);
    EXPECT_EQ(PosixTimeZone::offsetAt(ny, utc(2027, 11, 7, 6), &dst), -5 * kHour);
    EXPECT_FALSE(dst);
}

// Chatham: +12:45, with DST changes at 02:45 and 03:45 local.
TEST(PosixTimeZone, Chatham)
{
    EXPECT_EQ(offset("Pacific/Chatham", utc(2027, 1, 15, 12)), 13 * kHour + 45 * 60);
    EXPECT_EQ(offset("Pacific/Chatham", utc(2027, 7, 15, 12)), 12 * kHour + 45 * 60);
}

TEST(PosixTimeZone, ReadsTheForms)
{
    PosixTimeZone::Rule r{};

    ASSERT_TRUE(PosixTimeZone::parse("UTC0", r));
    EXPECT_EQ(r.stdOffset, 0);
    EXPECT_FALSE(r.hasDst);

    ASSERT_TRUE(PosixTimeZone::parse("<-0330>3:30", r));
    EXPECT_EQ(r.stdOffset, -(3 * kHour + 30 * 60));

    // DST offset defaults to an hour ahead; dates default to the US rule.
    ASSERT_TRUE(PosixTimeZone::parse("EST5EDT", r));
    EXPECT_EQ(r.dstOffset, -4 * kHour);
    EXPECT_EQ(r.start.month, 3);
    EXPECT_EQ(r.end.month, 11);

    // A change time beyond 24 hours, as Jerusalem's.
    ASSERT_TRUE(PosixTimeZone::parse("IST-2IDT,M3.4.4/26,M10.5.0", r));
    EXPECT_EQ(r.start.time, 26 * kHour);
}

TEST(PosixTimeZone, RefusesWhatNewlibWouldMisread)
{
    PosixTimeZone::Rule r{};
    EXPECT_FALSE(PosixTimeZone::parse(nullptr, r));
    EXPECT_FALSE(PosixTimeZone::parse("", r));
    EXPECT_FALSE(PosixTimeZone::parse("AB0", r));                              // Name too short
    EXPECT_FALSE(PosixTimeZone::parse("GMT", r));                              // No offset
    EXPECT_FALSE(PosixTimeZone::parse("<-02>2<-01>,M3.5.0/-1,M10.5.0/0", r));  // Negative time
    EXPECT_FALSE(PosixTimeZone::parse("EST5EDT,J60,J300", r));                 // Julian days
    EXPECT_FALSE(PosixTimeZone::parse("CET-1CEST,M3.5.0,M13.5.0", r));         // Month 13
    EXPECT_FALSE(PosixTimeZone::parse("CET-1CEST,M3.5.0", r));                 // One date
    EXPECT_FALSE(PosixTimeZone::parse("UTC0 ", r));                            // Trailing text
}
