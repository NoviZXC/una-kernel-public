/**
 ******************************************************************************
 * @file    GlanceListOrder.hpp
 * @brief   Which row of the Glances wheel to stay on when the list changes
 ******************************************************************************
 */

#ifndef GLANCE_LIST_ORDER_HPP
#define GLANCE_LIST_ORDER_HPP

#include <cstddef>
#include <cstdint>

#include "GlanceEntry.hpp"

namespace App {
namespace GlanceListOrder {

/// The identity of the wheel's first row, Notifications, which is the GUI's
/// own and has no app. No glance app has PID 0.
constexpr uint32_t kNotifications = 0;

/// The glances in @p list: none for a null list.
inline size_t Count(const GlanceList *list)
{
    return list != nullptr ? list->size() : 0;
}

/// The wheel row of the item with identity @p id: 0 for Notifications, glance
/// i of @p list at row i + 1. -1 if it is not in the list. A null list has
/// no glances.
inline int16_t FindRow(const GlanceList *list, uint32_t id)
{
    if (id == kNotifications) {
        return 0;
    }
    for (size_t i = 0; i < Count(list); ++i) {
        if ((*list)[i].pid() == id) {
            return static_cast<int16_t>(i + 1);
        }
    }
    return -1;
}

/**
 * @brief   The row to show after a new list arrives.
 * @details The same item, wherever the new list puts it: matched by app, not
 *          by place, so a glance appearing or going above the selected one
 *          does not move the user onto its neighbour. If the item itself has
 *          gone, the same place, clamped to the rows there now.
 * @param   list: the new list.
 * @param   id: the identity of the item shown until now.
 * @param   oldRow: the row it was on.
 */
inline int16_t KeepRow(const GlanceList *list, uint32_t id, int16_t oldRow)
{
    const int16_t row = FindRow(list, id);
    if (row >= 0) {
        return row;
    }
    const int16_t last = static_cast<int16_t>(Count(list));   // rows are 0..size
    if (oldRow < 0) {
        return 0;
    }
    return oldRow > last ? last : oldRow;
}

/// The identity of the item on wheel row @p row of @p list.
inline uint32_t IdAtRow(const GlanceList *list, int16_t row)
{
    if (row <= 0 || static_cast<size_t>(row) > Count(list)) {
        return kNotifications;
    }
    return (*list)[static_cast<size_t>(row) - 1].pid();
}

/**
 * @brief   Visit the glances of a wheel of @p n glances, nearest row @p at
 *          first.
 * @details The rows are 0 (Notifications) and 1..n, in a ring, as the wheel
 *          turns. @p visit(i) is called once for each glance i (0..n-1, at
 *          row i + 1), by distance from @p at around the ring: that row, then
 *          the one below and the one above, then two below and two above, and
 *          so on. An @p at past the last row counts as Notifications.
 *          The glances are started in this order, so when the kernel can start
 *          only some of them, those are the ones the user sees first.
 */
template <class Visit>
void ForEachNearestFirst(size_t n, size_t at, Visit visit)
{
    const size_t rows = n + 1;
    if (at >= rows) {
        at = 0;
    }
    auto glanceAt = [&](size_t row) {
        if (row != 0) {
            visit(row - 1);
        }
    };
    glanceAt(at);
    for (size_t d = 1; 2 * d <= rows; ++d) {
        const size_t below = (at + d) % rows;
        const size_t above = (at + rows - d) % rows;
        glanceAt(below);
        if (above != below) {
            glanceAt(above);
        }
    }
}

} // namespace GlanceListOrder
} // namespace App

#endif // GLANCE_LIST_ORDER_HPP
