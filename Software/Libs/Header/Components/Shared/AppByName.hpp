/**
 ******************************************************************************
 * @file    AppByName.hpp
 * @brief   Find the app that goes with a glance, by name
 ******************************************************************************
 */

#ifndef APP_BY_NAME_HPP
#define APP_BY_NAME_HPP

#include <cstdint>
#include <cstring>
#include <vector>

#include "AppTypes.hpp"

namespace App {

/**
 * @brief   GUI PID of the one app in @p apps named @p name.
 * @details The whole name, case included. 0 if there is none, if @p name is
 *          empty, or if the app has no GUI to open. Also 0 if two apps share
 *          the name: the list is sorted by use, so taking the first would open
 *          one or the other from day to day.
 */
inline uint32_t FindGuiPidByName(const std::vector<Item> &apps, const char *name)
{
    if (name == nullptr || name[0] == '\0') {
        return 0;
    }

    uint32_t pid = 0;
    for (const Item &app : apps) {
        if (app.pidGUI == 0 || std::strncmp(app.name, name, kNameLen) != 0) {
            continue;
        }
        if (pid != 0) {
            return 0;
        }
        pid = app.pidGUI;
    }
    return pid;
}

} // namespace App

#endif // APP_BY_NAME_HPP
