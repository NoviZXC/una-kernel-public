/**
 * Host unit tests for App::GlanceListOrder -- which row of the Glances wheel
 * the user stays on when a new list arrives.
 *
 * These tests pin the rule: the user stays on the same app wherever the new
 * list puts it, and if that app has gone, on the same place, clamped to the
 * rows left.
 */

#include <cstdint>

#include <gtest/gtest.h>

#include "Components/Shared/GlanceListOrder.hpp"

namespace {

namespace Order = App::GlanceListOrder;

// A published list of name-only entries with these pids, in this order.
App::GlanceListRef List(std::initializer_list<uint32_t> pids)
{
    App::GlanceList::Builder b(static_cast<uint16_t>(pids.size()));
    for (uint32_t pid : pids) {
        b.push(App::MakeGlanceName("G", pid));
    }
    return b.publish();
}

TEST(GlanceListOrder, NotificationsIsAlwaysTheFirstRow)
{
    EXPECT_EQ(Order::FindRow(List({}).get(), Order::kNotifications), 0);
    EXPECT_EQ(Order::FindRow(List({11, 22}).get(), Order::kNotifications), 0);
}

TEST(GlanceListOrder, GlancesFollowNotifications)
{
    const App::GlanceListRef list = List({11, 22, 33});
    EXPECT_EQ(Order::FindRow(list.get(), 11), 1);
    EXPECT_EQ(Order::FindRow(list.get(), 33), 3);
    EXPECT_EQ(Order::FindRow(list.get(), 44), -1);
}

// A glance appears above the selected one: the user stays on their app, one
// row further down, not on whatever moved into their old row.
TEST(GlanceListOrder, KeepsTheAppWhenOneIsAddedAbove)
{
    const App::GlanceListRef before = List({11, 33});
    const int16_t row = Order::FindRow(before.get(), 33);
    ASSERT_EQ(row, 2);
    EXPECT_EQ(Order::KeepRow(List({11, 22, 33}).get(), 33, row), 3);
}

TEST(GlanceListOrder, KeepsTheAppWhenOneGoesAbove)
{
    EXPECT_EQ(Order::KeepRow(List({22, 33}).get(), 33, 3), 2);
}

// The selected app itself goes: the same place, clamped to the rows left.
TEST(GlanceListOrder, AnAppThatGoesLeavesTheUserInPlace)
{
    EXPECT_EQ(Order::KeepRow(List({11, 33}).get(), 22, 2), 2);
    EXPECT_EQ(Order::KeepRow(List({11}).get(), 33, 3), 1);
    EXPECT_EQ(Order::KeepRow(List({}).get(), 33, 3), 0);
}

TEST(GlanceListOrder, NotificationsStaysNotifications)
{
    EXPECT_EQ(Order::KeepRow(List({11, 22, 33}).get(), Order::kNotifications, 0), 0);
}

TEST(GlanceListOrder, IdAtRowIsTheInverseOfFindRow)
{
    const App::GlanceListRef list = List({11, 22, 33});
    for (int16_t row = 0; row <= 3; ++row) {
        EXPECT_EQ(Order::FindRow(list.get(), Order::IdAtRow(list.get(), row)), row);
    }
    EXPECT_EQ(Order::IdAtRow(list.get(), 9), Order::kNotifications);
    EXPECT_EQ(Order::IdAtRow(List({}).get(), 1), Order::kNotifications);
}

} // namespace
