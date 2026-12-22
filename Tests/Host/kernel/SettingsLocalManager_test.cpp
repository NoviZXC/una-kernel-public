// The time zone in local_settings.json: written by name, read back as the same
// zone, and Auto for anything that names no zone in the table.

#include "Settings/SettingsLocalManager.hpp"

#include <gtest/gtest.h>

#include <cstring>
#include <string>

#include "Time/TimeZoneTable.hpp"
#include "main.h"  // The fake's: SETTINGS_LOCAL_FILE_FULL_PATH

namespace {

class SettingsLocalTimeZone : public ::testing::Test {
protected:
    void SetUp() override
    {
        FS::FakeVolume::Reset();
        manager().setDefault();
    }
    void TearDown() override { FS::FakeVolume::Reset(); }

    static Settings::LocalManager &manager() { return Settings::LocalManager::GetInstance(); }
    static std::string &file() { return FS::FakeVolume::files[SETTINGS_LOCAL_FILE_FULL_PATH]; }

    // The zone after loading a file with this text, starting from Sydney so
    // that Auto is the file's doing.
    static int16_t zoneLoadedFrom(const std::string &json)
    {
        WatchSettingsLocal s = manager().getSettings();
        s.clock.timeZone = TimeZoneTable::find("Australia/Sydney");
        EXPECT_TRUE(manager().saveSettings(s));
        file() = json;
        EXPECT_TRUE(manager().load());
        return manager().getSettings().clock.timeZone;
    }
};

}  // namespace

TEST_F(SettingsLocalTimeZone, DefaultIsAuto)
{
    EXPECT_EQ(manager().getSettings().clock.timeZone, TimeZoneTable::kAuto);
    EXPECT_NE(file().find("\"timeZone\":\"\""), std::string::npos) << file();
}

TEST_F(SettingsLocalTimeZone, IsStoredByName)
{
    WatchSettingsLocal s = manager().getSettings();
    s.clock.timeZone = TimeZoneTable::find("Europe/London");
    ASSERT_TRUE(manager().saveSettings(s));
    EXPECT_NE(file().find("\"timeZone\":\"Europe/London\""), std::string::npos) << file();
}

// Every zone, with the other settings at their longest, so the file is as
// large as it gets: one too large for the manager's buffer fails to save.
TEST_F(SettingsLocalTimeZone, EveryZoneSurvivesARestart)
{
    WatchSettingsLocal s = manager().getSettings();
    s.watchfaceAppId = 0xFEDCBA9876543210u;
    for (WatchSettingsLocal::Sleep::Window &w : s.sleep.days) {
        w.startMin = 1439;
        w.endMin = 1438;
    }

    for (int16_t i = 0; i < static_cast<int16_t>(TimeZoneTable::kZoneCount); ++i) {
        const char *name = TimeZoneTable::kZones[i].name;
        s.clock.timeZone = i;
        ASSERT_TRUE(manager().saveSettings(s)) << name;

        const std::string saved = file();
        manager().setDefault();
        file() = saved;
        ASSERT_TRUE(manager().load()) << name;
        EXPECT_TRUE(manager().getSettings().clock == s.clock) << name;
        EXPECT_EQ(manager().getSettings().watchfaceAppId, s.watchfaceAppId) << name;
    }
}

TEST_F(SettingsLocalTimeZone, ReadsAnEditedFile)
{
    EXPECT_EQ(zoneLoadedFrom(R"({"version":6,"clock":{"timeZone":"Asia/Kolkata"}})"),
              TimeZoneTable::find("Asia/Kolkata"));
}

// Written before version 6.
TEST_F(SettingsLocalTimeZone, FileWithoutAZoneIsAuto)
{
    EXPECT_EQ(zoneLoadedFrom(R"({"version":5,"clock":{"format":1,"seconds":false,"dateOrder":1}})"),
              TimeZoneTable::kAuto);
    EXPECT_EQ(manager().getSettings().clock.format, WatchSettingsLocal::Clock::FMT_12H);
    EXPECT_EQ(manager().getSettings().clock.dateOrder, WatchSettingsLocal::Clock::DATE_MDY);
}

TEST_F(SettingsLocalTimeZone, AnythingElseIsAuto)
{
    EXPECT_EQ(zoneLoadedFrom(R"({"version":6,"clock":{"timeZone":""}})"), TimeZoneTable::kAuto);
    EXPECT_EQ(zoneLoadedFrom(R"({"version":6,"clock":{"timeZone":"Mars/Olympus_Mons"}})"), TimeZoneTable::kAuto);
    EXPECT_EQ(zoneLoadedFrom(R"({"version":6,"clock":{"timeZone":3}})"), TimeZoneTable::kAuto);
}
