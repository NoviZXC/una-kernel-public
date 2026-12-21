/**
 ******************************************************************************
 * @file    TimeZoneTable.cpp
 * @brief   Lookups in the time zone table. The table is in TimeZoneData.cpp.
 ******************************************************************************
 */

#include "Time/TimeZoneTable.hpp"

namespace TimeZoneTable {

int16_t find(std::string_view name)
{
    if (name.empty()) {
        return kAuto;
    }
    for (uint16_t i = 0; i < kZoneCount; ++i) {
        if (name == kZones[i].name) {
            return static_cast<int16_t>(i);
        }
    }
    return kAuto;
}

const Zone *get(int16_t index)
{
    if (index < 0 || index >= static_cast<int16_t>(kZoneCount)) {
        return nullptr;
    }
    return &kZones[index];
}

const char *settingName(int16_t index)
{
    const Zone *zone = get(index);
    return zone != nullptr ? zone->name : "";
}

} /* namespace TimeZoneTable */
