// The time zone has to survive the RTC backup register for every offset the
// phone may send: UTC-12:00 to UTC+14:00 in 15-minute steps.

#include "Drivers/STM32U5xx/RtcTimeZoneBackup.hpp"

#include <gtest/gtest.h>

namespace Backup = Driver::RtcTimeZoneBackup;

namespace
{

constexpr int skStep = 15 * 60;
constexpr int skMin  = -12 * 3600;
constexpr int skMax  = 14 * 3600;

} // namespace

TEST(RtcTimeZoneBackup, EveryOffsetSurvivesTheRegister)
{
    for (int tz = skMin; tz <= skMax; tz += skStep) {
        const uint32_t raw = Backup::encode(tz);
        EXPECT_TRUE(Backup::isSet(raw)) << "tz " << tz;
        EXPECT_EQ(Backup::decode(raw), tz);
    }
}

// The register holds standard time: the phone's offset less up to two hours of DST.
TEST(RtcTimeZoneBackup, StandardOffsetBelowTheWireRangeSurvives)
{
    const int tz = skMin - 2 * 3600;
    EXPECT_EQ(Backup::decode(Backup::encode(tz)), tz);
}

TEST(RtcTimeZoneBackup, ClearedRegisterHoldsNoTimeZone)
{
    EXPECT_FALSE(Backup::isSet(0));
    EXPECT_EQ(Backup::decode(0), 0);
}

TEST(RtcTimeZoneBackup, UtcReadsAsSet)
{
    EXPECT_TRUE(Backup::isSet(Backup::encode(0)));
}

// Registers written by earlier firmware: the offset in seconds under 0x32F2.
TEST(RtcTimeZoneBackup, ReadsTheSecondsFormat)
{
    const uint32_t plusOneHour   = (3600u << 16) | 0x32F2u;
    const uint32_t minusFiveHours =
            (static_cast<uint32_t>(static_cast<uint16_t>(-18000)) << 16) | 0x32F2u;

    EXPECT_TRUE(Backup::isSet(plusOneHour));
    EXPECT_EQ(Backup::decode(plusOneHour), 3600);
    EXPECT_TRUE(Backup::isSet(minusFiveHours));
    EXPECT_EQ(Backup::decode(minusFiveHours), -18000);
}
