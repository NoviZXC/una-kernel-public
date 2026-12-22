/**
 ******************************************************************************
 * @file    TimeZoneTable.hpp
 * @brief   The time zones the watch offers in Settings > Clock > Time Zone.
 *
 * The data is generated from the IANA tz database by
 * Software/Utilities/Scripts/time_zones/gen_time_zone_table.py, into
 * TimeZoneData.cpp. Zones are grouped by region, and sorted by label within
 * one, so a region is one run of entries.
 *
 * A zone is identified by its index here while the watch runs, and by its
 * IANA name in the settings file, so a later table can reorder zones.
 ******************************************************************************
 */

#ifndef TIME_ZONE_TABLE_HPP
#define TIME_ZONE_TABLE_HPP

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace TimeZoneTable {

struct Zone {
    const char *name;   ///< IANA name, e.g. "Europe/London". Stored in the settings file.
    const char *label;  ///< City shown on the watch, ASCII.
    const char *rule;   ///< POSIX TZ rule, e.g. "GMT0BST,M3.5.0/1,M10.5.0".
    uint8_t region;     ///< Index in kRegions.
};

struct Region {
    const char *label;  ///< Shown on the watch, ASCII.
    uint16_t first;     ///< Index in kZones of the region's first zone.
    uint16_t count;     ///< Number of zones in the region.
};

extern const char kTzdataVersion[];
extern const Zone kZones[];
extern const uint16_t kZoneCount;
extern const Region kRegions[];
extern const uint8_t kRegionCount;

/// The longest rule the watch can apply. TimePorting keeps room for it.
constexpr std::size_t kMaxRuleLength = 63;

/// No zone picked: the watch shows the phone's zone.
constexpr int16_t kAuto = -1;

/**
 * @brief   Index of the zone with an IANA name.
 * @return  kAuto if @p name is empty or not in the table.
 */
int16_t find(std::string_view name);

/**
 * @brief   The zone at an index.
 * @return  nullptr for kAuto or an index outside the table.
 */
const Zone *get(int16_t index);

/**
 * @brief   IANA name to store for a zone index: "" for Auto.
 */
const char *settingName(int16_t index);

} /* namespace TimeZoneTable */

#endif /* TIME_ZONE_TABLE_HPP */
